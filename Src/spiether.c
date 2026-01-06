/*
 *  SPIETHER SPIder device driver for Amgias with clockports
 *
 *  Changes copyright 2026 Aidan Holmes
 *
 *  This program is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, either version 3 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#include "device.h"
#include "debug.h"
#include "timing.h"
#include <devices/sana2.h>
#include <utility/utility.h>
#include "enc28j60.h"
#include "nic.h"
#include "spi.h"
#include "config_file.h"
#include <string.h>
#include <utility/hooks.h>
#include <clib/utility_protos.h>

/*! Returns the minimum of two values */
#define MIN(a,b)			((a) < (b) ? (a) : (b))

#define SANA_PACKET_FILTERING 1

UWORD supportedCmds[] = {
	NSCMD_DEVICEQUERY,
	CMD_WRITE,
	CMD_READ,
	S2_BROADCAST,
	S2_CONFIGINTERFACE,
	S2_ONLINE,
	S2_OFFLINE,
	S2_ONEVENT,
	S2_GETGLOBALSTATS,
	S2_GETSTATIONADDRESS,
	S2_DEVICEQUERY,
	0
};

// standard List reset call without needing later NDK and libs
static void _resetList(struct List *l)
{
	l->lh_Tail = NULL;
	l->lh_Head = (struct Node *)&l->lh_Tail;
	l->lh_TailPred = (struct Node *)&l->lh_Head;
}

static BOOL rxHandler(struct LibDevBase *base);

typedef BOOL __asm (*etherspi_bmfunc_t)(register __a0 APTR dst, register __a1 APTR src, register __d0 LONG size);

typedef struct {
	struct MinNode		node;
	etherspi_bmfunc_t	copyfrom;
	etherspi_bmfunc_t	copyto;
	etherspi_bmfunc_t	copyfrom16;
	etherspi_bmfunc_t	copyto16;
	etherspi_bmfunc_t	copyfrom32;
	etherspi_bmfunc_t	copyto32;
#if SANA_PACKET_FILTERING
	struct Hook 		*pktHook; // optional callback to filter packets
#endif
} etherspi_buffer_funcs_t;


struct SpiEtherData
{
	unsigned char			frame[NIC_MTU + sizeof(nic_eth_hdr_t)]; // Add first to be 32bit aligned
	ULONG 					flags;
	struct SignalHandler 	sigReceive;
	volatile struct List	read_list;
	struct SignalSemaphore	read_list_sem;
	etherspi_buffer_funcs_t	*bf;
	BOOL	 				online;
	struct Sana2DeviceStats global_stats;
	struct List				event_list;
	ULONG 					error_flags;
};

void newGlobalStats(struct LibDevBase *base)
{
	struct SpiEtherData *ethdrv = (struct SpiEtherData*)base->libData;
	struct Device *TimerBase = base->timer->io_Device;
	
	memset(&ethdrv->global_stats, 0, sizeof(struct Sana2DeviceStats));
	GetSysTime(&ethdrv->global_stats.LastStart);
}

__inline BOOL deviceBeginIO(struct LibDevBase *base, struct IORequest *ior)
{
	struct SpiEtherData *ethdrv = (struct SpiEtherData*)base->libData;
	struct IOSana2Req *ios2 = (struct IOSana2Req*)ior;
	
	if (ior->io_Command == CMD_READ){
		if (ios2->ios2_BufferManagement == NULL) {
			ior->io_Error = S2ERR_BAD_ARGUMENT;
			ios2->ios2_WireError = S2WERR_BUFF_ERROR;
			replyIO(base,ior);
			return TRUE ; // handled
		}else{
			ObtainSemaphore(&ethdrv->read_list_sem);
			AddTail((struct List *)&ethdrv->read_list, (struct Node*)ior);
			ReleaseSemaphore(&ethdrv->read_list_sem);
			ior->io_Flags &= ~SANA2IOF_QUICK; // Same as IOF_QUICK
			return TRUE ; // handled
		}
	}
	return FALSE ; // not handled
}

__inline static BOOL device_node_is_in_list(struct Node *node, struct List *list)
{
	struct Node *n;

	for (n = list->lh_Head; n; n = n->ln_Succ) {
		if (n == node) {
			return TRUE;
		}
	}
	return FALSE;
}

static void device_query(struct IOSana2Req *req)
{
	struct Sana2DeviceQuery *query;

	/* Answer device query message */
	query = req->ios2_StatData;
	query->DevQueryFormat = 0;
	query->DeviceLevel = 0;

	/* Some fields are not always present */
	if (query->SizeAvailable >= 18) {
		query->AddrFieldSize = NIC_MACADDR_SIZE * 8;
	}
	if (query->SizeAvailable >= 22) {
		query->MTU = NIC_MTU;
	}
	if (query->SizeAvailable >= 26) {
		query->BPS = NIC_BPS;
	}
	if (query->SizeAvailable >= 30) {
		query->HardwareType = S2WireType_Ethernet;
	}

	query->SizeSupplied = MIN(query->SizeAvailable, 30);
}

/*
	initMainProcess called when process is starting up. 
	This is called just before the device has completed the libdev_initalise from OpenDevice exec function.
	sigs allows creation of further signal handlers from hardware. Standard handlers are termination, idle and message handling
	with termination handler already setup in sigs and idle and message handling setup after initMainProcess (not in sigs yet)
*/
__inline BOOL initMainProcess(struct LibDevBase *base, struct SignalHandlers *sigs)
{
	struct SpiEtherData *ethdrv;
	BOOL ok = FALSE ;
	struct ClockportConfig config;
		
	if (!(base->libData = ethdrv = (struct SpiEtherData*) AllocVec(sizeof(struct SpiEtherData), MEMF_CLEAR | MEMF_ANY))){
		D(DebugPrint(ERROR_LEVEL,"initMainProcess: failed to allocate memory for driver data. Exiting...\n"));
		return FALSE ;
	}
	// device initialise
	ethdrv->sigReceive.sig = AllocSignal(-1);
	ethdrv->sigReceive.fn = rxHandler;
	if (ethdrv->sigReceive.sig < 0) {
		D(DebugPrint(ERROR_LEVEL,"Failed to allocate signal bit\n"));
		goto exit;
	}
	
	base->deviceType = NSDEVTYPE_SANA2 ;
	base->supportedCmds = supportedCmds;
	
	_resetList(&ethdrv->event_list);
	
	addSignalHandler(sigs, &ethdrv->sigReceive);
	_resetList((struct List*)&ethdrv->read_list);
	InitSemaphore(&ethdrv->read_list_sem);
	
	read_and_parse_config_file(&config);
	spi_initialize(&config, ethdrv->sigReceive.sig);
	spi_set_speed(SPI_MHZ(20));
	timer_delay(TIMER_MILLIS(1));
	ethdrv->online = FALSE ;
	ethdrv->error_flags = 0;
	
	if (nic_init() != 0){
		D(DebugPrint(ERROR_LEVEL, "Failed to initialise NIC\n"));
		goto exit;
	}
	
	spi_reset_interrupt(); // reset interrupt
	
	ok = TRUE;
exit:
	if (!ok){
		if (ethdrv->sigReceive.sig >= 0){
			FreeSignal(ethdrv->sigReceive.sig);
			ethdrv->sigReceive.sig = -1;
		}
		if (ethdrv){
			FreeVec(ethdrv);
			ethdrv = NULL;
		}
	}
	// Return FALSE to fail initialisation
	return ok ;
}

/*
	deviceOpen called for each OpenDevice call from client. Full access to flags and requested unit number.
	Return FALSE to fail the open (wrong unit or hardware issue).
*/
__inline BOOL deviceOpen(struct LibDevBase *base, ULONG unit, ULONG flags, struct IORequest *ior)
{
	//struct SpiEtherData *ethdrv = (struct SpiEtherData*)base->libData;
	etherspi_buffer_funcs_t *buffn;
	ULONG *ptag = NULL ;
	struct IOSana2Req *ios2 = NULL;
	etherspi_bmfunc_t copyfrom16=NULL, copyfrom32=NULL, copyto16=NULL, copyto32=NULL;
	
	D(DebugPrint(DEBUG_LEVEL, "deviceOpen: unit %u, flags 0x%08X, ior %p\n", unit, flags, ior));
	
	if (unit != 0){
		return FALSE ;
	}
	
	if (!(buffn = (etherspi_buffer_funcs_t*)AllocVec(sizeof(etherspi_buffer_funcs_t), MEMF_CLEAR | MEMF_ANY))){
		return FALSE ;
	}
	
	ios2 = (struct IOSana2Req*)ior;
	
	if (!ios2->ios2_BufferManagement){
		return FALSE;
	}
	
	// Note that buffer management tags can be NULL. This cannot be treated as an error
	// and device should continue to open.
	for (ptag = (ULONG*)ios2->ios2_BufferManagement; *ptag != TAG_DONE; ptag+=2){
		if (*ptag == S2_CopyFromBuff){
			buffn->copyfrom = (etherspi_bmfunc_t)*(ptag+1);
		}else if (*ptag == S2_CopyToBuff){
			buffn->copyto = (etherspi_bmfunc_t)*(ptag+1);
#if SANA_PACKET_FILTERING
		}else if (*ptag == S2_PacketFilter){
			buffn->pktHook = (struct Hook*)*(ptag+1);
#endif
		}else if (*ptag == S2_CopyToBuff16){
			copyto16 = (etherspi_bmfunc_t)*(ptag+1);
		}else if (*ptag == S2_CopyFromBuff16){
			copyfrom16 = (etherspi_bmfunc_t)*(ptag+1);
		}else if (*ptag == S2_CopyToBuff32){
			copyto32 = (etherspi_bmfunc_t)*(ptag+1);
		}else if (*ptag == S2_CopyFromBuff32){
			copyfrom32 = (etherspi_bmfunc_t)*(ptag+1);
		}
	}
	
	// Prefer 32bit or 16bit copy routines if they exist
	if (copyfrom32){
		buffn->copyfrom = copyfrom32;
		D(DebugPrint(DEBUG_LEVEL, "deviceOpen: using 32bit copyfrom\n"));
	}else if(copyfrom16){
		buffn->copyfrom = copyfrom16;
		D(DebugPrint(DEBUG_LEVEL, "deviceOpen: using 16bit copyfrom\n"));
	}
	if (copyto32){
		buffn->copyto = copyto32;
		D(DebugPrint(DEBUG_LEVEL, "deviceOpen: using 32bit copyto\n"));
	}else if(copyto16){
		buffn->copyto = copyto16;
		D(DebugPrint(DEBUG_LEVEL, "deviceOpen: using 16bit copyto\n"));
	}

	ios2->ios2_BufferManagement = (APTR)buffn;
	ior->io_Error = 0;
	ior->io_Unit = (struct Unit*)unit;
	ior->io_Device = (struct Device *)base;
	
	return TRUE;
}

__inline void deviceClose(struct LibDevBase *base, struct IORequest *ior)
{
	struct IOSana2Req *ios2 = NULL;
	
	ior->io_Unit = (struct Unit*)-1;
	ior->io_Device = (struct Device*)-1;
	ios2 = (struct IOSana2Req*)ior;
	
	if (ios2->ios2_BufferManagement){
		FreeVec(ios2->ios2_BufferManagement);
		ios2->ios2_BufferManagement = NULL;
	}
	D(DebugPrint(DEBUG_LEVEL,"deviceClose: closing %p\n", ior));
}

/*
	exitMainProcess called when process is terminating. 
	Use this to free memory and other allocated resources before the process terminates
*/
__inline void exitMainProcess(struct LibDevBase *base)
{
	struct SpiEtherData *ethdrv = (struct SpiEtherData*)base->libData;
	
	// Perform clean up of process and driver data
	if (ethdrv->sigReceive.sig >= 0){
		FreeSignal(ethdrv->sigReceive.sig);
	}
	
	if (base->libData){
		FreeVec(base->libData);
		base->libData = NULL;
	}
	D(DebugPrint(DEBUG_LEVEL,"exitMainProcess: closing driver\n"));
}

/*
	Messages to the working cmdHandler process. 
	Signals that a new device call has been made
*/

__inline void transmit(struct SpiEtherData *ethdrv, struct IOSana2Req* ios2)
{
	etherspi_buffer_funcs_t *bf = NULL;
	nic_eth_hdr_t *hdr = (nic_eth_hdr_t*)ethdrv->frame;
	
	/* Assemble packet in buffer */
	bf = (etherspi_buffer_funcs_t*)ios2->ios2_BufferManagement;

	if (ios2->ios2_Req.io_Flags & SANA2IOF_RAW) {
		/* Verbatim */
		bf->copyfrom(ethdrv->frame, ios2->ios2_Data, ios2->ios2_DataLength);
	} else {
		/* Build header */
		hdr->type = ios2->ios2_PacketType;
		nic_get_mac_address(hdr->src);
		memcpy(hdr->dest, ios2->ios2_DstAddr, NIC_MACADDR_SIZE);
		bf->copyfrom(&hdr[1], ios2->ios2_Data, ios2->ios2_DataLength);
	}
	
	++ethdrv->global_stats.PacketsSent;

	/* Write */
	if (nic_send(ethdrv->frame, ios2->ios2_DataLength + ((ios2->ios2_Req.io_Flags & SANA2IOF_RAW) ? 0 : sizeof(nic_eth_hdr_t))) < 0){
		ethdrv->error_flags |= S2EVENT_TX | S2EVENT_ERROR;
	}

	ios2->ios2_Req.io_Error = 0;
}

static void eventErrors(struct LibDevBase *base)
{
	struct IOSana2Req *ios2 = NULL; 
	struct Node *next = NULL, *n = NULL ;
	struct SpiEtherData *ethdrv = (struct SpiEtherData*)base->libData;
	// Process any waiting client events
    Forbid();
	if (!IsListEmpty(&ethdrv->event_list)){
		n = ethdrv->event_list.lh_Head;
		do{
			next = n->ln_Succ ;
			ios2 = (struct IOSana2Req*)n;
			if (ios2->ios2_WireError & ethdrv->error_flags){
				Remove(n);
				ios2->ios2_WireError &= ethdrv->error_flags;
				replyIO(base, (struct IORequest*)ios2);
				D(DebugPrint(DEBUG_LEVEL,"eventErrors: replied to IO %p with event mask 0x%08X\n", ios2, ios2->ios2_WireError));
				break;
			}
			n = next;
		}while(n);
	}
    Permit();
	ethdrv->error_flags = 0;
}

static void changeOnlineStatus(struct LibDevBase *base, BOOL online)
{
	//struct IOSana2Req *ios2 = NULL; 
	//struct Node *next = NULL, *n = NULL ;
	struct SpiEtherData *ethdrv = (struct SpiEtherData*)base->libData;
	
	D(DebugPrint(DEBUG_LEVEL,"changeOnlineStatus: status updated to %s\n", online?"online":"offline"));
	if (online && !ethdrv->online){
		newGlobalStats(base);
		nic_online();
		ethdrv->online = TRUE ;
	}else if(!online && ethdrv->online){
		nic_offline();
		ethdrv->online = FALSE;
	}//else{
		// No change, but still check events
	//}
	
	ethdrv->error_flags |= (ethdrv->online?S2EVENT_ONLINE:S2EVENT_OFFLINE);
	eventErrors(base); // immediately event the online status to waiting io requests. This may event other waiting events
}

__inline BOOL msgHandler(struct LibDevBase *base)
{
	struct IORequest *ior = NULL;
	struct IOSana2Req *ios2 = NULL;
	struct SpiEtherData *ethdrv = (struct SpiEtherData*)base->libData;
	BOOL noReply = FALSE;
	
	if (!(ior = getInProgressIO(base))){
		ior = getNextIO(base);
	}
	if (ior){
		ios2 = (struct IOSana2Req*)ior;
		ios2->ios2_Req.io_Error = 0;
		if (ior->io_Message.mn_Length < sizeof(struct IOSana2Req)){
			ior->io_Error = IOERR_BADLENGTH;
		}else{
			switch (ior->io_Command){
				case S2_BROADCAST:
					memset(ios2->ios2_DstAddr, 0xff, NIC_MACADDR_SIZE);
					// fall through to write
				case CMD_WRITE:
					if ( ((ios2->ios2_Req.io_Flags & SANA2IOF_RAW) && ios2->ios2_DataLength > NIC_MTU+14) ||
					     (!(ios2->ios2_Req.io_Flags & SANA2IOF_RAW) && ios2->ios2_DataLength > NIC_MTU) ){
						ios2->ios2_Req.io_Error = S2ERR_MTU_EXCEEDED;
					}else if(ios2->ios2_BufferManagement == NULL) {
						ior->io_Error = S2ERR_BAD_ARGUMENT;
						ios2->ios2_WireError = S2WERR_BUFF_ERROR;
					}else if(!ethdrv->online){
						D(DebugPrint(ERROR_LEVEL, "msgHandler: failed to process CMD_WRITE due to driver offline\n"));
						ios2->ios2_Req.io_Error = S2ERR_OUTOFSERVICE;
						ios2->ios2_WireError = S2WERR_UNIT_OFFLINE;
					}else{
						transmit(ethdrv, ios2);
					}
					break;
				case S2_CONFIGINTERFACE:
					ethdrv->global_stats.Reconfigurations = 1; // can only do this once
					nic_set_mac_address(ios2->ios2_SrcAddr);
					// Fall through to go online
				case S2_ONLINE:
					D(DebugPrint(DEBUG_LEVEL,"msgHandler: online request %p\n", ios2));
					changeOnlineStatus(base, TRUE);
					break;
				case S2_OFFLINE:
					D(DebugPrint(DEBUG_LEVEL,"msgHandler: offline request %p\n", ios2));
					changeOnlineStatus(base, FALSE);
					break;
				case S2_ONEVENT:
					D(DebugPrint(DEBUG_LEVEL,"msgHandler: onevent request %p, mask 0x%08X\n", ios2, ios2->ios2_WireError));
					if (ios2->ios2_WireError == 0){
						ios2->ios2_Req.io_Error = S2ERR_NOT_SUPPORTED;
						ios2->ios2_WireError = S2WERR_BAD_EVENT;
						break;
					}
					if ((ios2->ios2_WireError & S2EVENT_ONLINE) && ethdrv->online){
						ios2->ios2_WireError = S2EVENT_ONLINE; // 
					}else if ((ios2->ios2_WireError & S2EVENT_OFFLINE) && !ethdrv->online){
						ios2->ios2_WireError = S2EVENT_OFFLINE; // 
					}else{
						noReply = TRUE ;
						AddTail(&ethdrv->event_list, (struct Node *)ios2);
					}
					// The online/offline events return immediately regardless of other event flags
					// being waited on.
					break;
				case S2_GETGLOBALSTATS:
					memcpy(ios2->ios2_StatData, &ethdrv->global_stats, sizeof(struct Sana2DeviceStats));
					break;
				//case S2_GETSPECIALSTATS:
				//	break; // Not implemented
				case S2_GETSTATIONADDRESS:
					nic_get_mac_address(ios2->ios2_SrcAddr);
					nic_get_mac_address(ios2->ios2_DstAddr);
					break;
				case S2_DEVICEQUERY:
					device_query(ios2);
					break;

				/* All other commands are treated as unsupported SANA2 commands */
				default:
					ior->io_Error = IOERR_NOCMD;
					ios2->ios2_WireError = S2WERR_GENERIC_ERROR;
					break;
					
			}
		}
		if (!noReply){
			replyIO(base,ior);
		}
	}
	// Only return FALSE if necessary to stop the process and exit
	return TRUE ;
}

#ifdef _DEBUG
static void dump_packet(const UBYTE *buf, unsigned int length)
{
	unsigned int n, m;
	const UBYTE *ptr;

	for (n = 0; n < length; n+=16) {
		ptr = &buf[n];
		for (m = 0; m < MIN(16, length - n); m++) {
			DebugPrint(DEBUG_LEVEL,"%02x ", ptr[m]);
		}
		for ( ; m < 16; m++) {
			DebugPrint(DEBUG_LEVEL,"   ");
		}
		for (m = 0; m < MIN(16, length - n); m++) {
			DebugPrint(DEBUG_LEVEL,"%c", (ptr[m] > 31) ? ptr[m] : '.');
		}
		DebugPrint(DEBUG_LEVEL,"\n");
	}
}
#endif

static BOOL rxHandler(struct LibDevBase *base)
{
	int len, n;
	ULONG filterRet = 1;
	struct IORequest *ior = NULL;
	struct IOSana2Req *ios2 = NULL;
	struct SpiEtherData *ethdrv = (struct SpiEtherData*)base->libData;
	nic_eth_hdr_t *hdr = NULL;
	etherspi_buffer_funcs_t *bf =NULL;
	UBYTE *buf = NULL ;
	
	D(DebugPrint(DEBUG_LEVEL, "rxHander: received interrupt signal\n"));

	nic_disable_interrupt();

	do {
		len = nic_recv(ethdrv->frame, NIC_MTU);
#ifdef _DEBUG
		if (len >= 0){
			D(DebugPrint(DEBUG_LEVEL,"rxHandler: received %d bytes:\n", len));
			//dump_packet(ethdrv->frame, len); // A bit noisy on output, disable for now
		}else{
			D(DebugPrint(DEBUG_LEVEL,"rxHandler: nic_recv returned %d\n", len));
		}
#endif
		
		if (len >= 0) {
			/* Packet received - search read list for read request of correct type */
			++ethdrv->global_stats.PacketsReceived;
			ObtainSemaphore(&ethdrv->read_list_sem);
			hdr = (nic_eth_hdr_t*)ethdrv->frame;
			if (!IsListEmpty(&ethdrv->read_list)){
				for (ios2 = (struct IOSana2Req*)ethdrv->read_list.lh_Head; ios2; ios2 = (struct IOSana2Req*)ios2->ios2_Req.io_Message.mn_Node.ln_Succ) {
					if (ios2->ios2_PacketType == hdr->type) {
						Remove((struct Node*)ios2);
						break;
					}
				}
			}
			ReleaseSemaphore(&ethdrv->read_list_sem);
			ior = (struct IORequest*)ios2;

			if (ios2) {
				/* Extract ethernet header data */
				memcpy(ios2->ios2_SrcAddr, hdr->src, NIC_MACADDR_SIZE);
				memcpy(ios2->ios2_DstAddr, hdr->dest, NIC_MACADDR_SIZE);
				
				/* Copy packet to io request buffer */
				bf = (etherspi_buffer_funcs_t*)ios2->ios2_BufferManagement;
				if (ior->io_Flags & SANA2IOF_RAW) {
					/* Verbatim */
					ios2->ios2_DataLength = len;
					ior->io_Flags = SANA2IOF_RAW;
					buf = ethdrv->frame;
				} else {
					/* Skip header */
					ios2->ios2_DataLength = len - sizeof(nic_eth_hdr_t);
					buf = (UBYTE *)&hdr[1];
					ior->io_Flags = 0;
				}
#if SANA_PACKET_FILTERING
				if (!bf->pktHook || (filterRet=CallHookPkt(bf->pktHook, ios2, ethdrv->frame))){
#endif
						bf->copyto(ios2->ios2_Data, buf, ios2->ios2_DataLength);
#if SANA_PACKET_FILTERING
				}
#endif

				ior->io_Flags |= SANA2IOF_BCAST;
				for (n = 0; n < NIC_MACADDR_SIZE; n++) {
					if (hdr->dest[n] != 0xff) {
						ior->io_Flags &= ~SANA2IOF_BCAST;
						break;
					}
				}

				ior->io_Error = 0;
#if SANA_PACKET_FILTERING
				if (filterRet){
					replyIO(base,ior);
				}else{
					ObtainSemaphore(&ethdrv->read_list_sem);
					// Add the IOR back to head
					AddHead((struct List*)&ethdrv->read_list, &ios2->ios2_Req.io_Message.mn_Node);
					ReleaseSemaphore(&ethdrv->read_list_sem);
				}
#else
				replyIO(base,ior);
#endif
			} else {
				// Do nothing and lose this data
				++ethdrv->global_stats.UnknownTypesReceived;
				D(DebugPrint(DEBUG_LEVEL,"rxHandler: orphan packet in queue\n"));
			}
		}else if (len == -2){
			++ethdrv->global_stats.BadData;
			ethdrv->error_flags |= S2EVENT_RX | S2EVENT_ERROR;
		}
	} while (len >= 0);
	
	// Enable global INT to trigger new interrupts
	nic_reset_interrupt();	
		
	// Only return FALSE if necessary to stop the process and exit
	return TRUE ;
}

/*
	Idle handling or timer requests from the driver.
	Trigger timeout can be altered through the base parameters 
	ULONG idle_sec;
	ULONG idle_microsec;
	This may trigger later than requested if other interrupts are taking longer to complete
	Use for watchdog checks to unlock the driver from missing interrupts
*/
__inline BOOL idleHandler(struct LibDevBase *base)
{
	struct SpiEtherData *ethdrv = (struct SpiEtherData*)base->libData;
	
	//D(DebugPrint(DEBUG_LEVEL,"idleHandler: tick\n"));
	// Send any events waiting
	eventErrors(base);
#ifdef _DEBUG
	spi_diag();
#endif
	if (nic_int_waiting()){ // Interrupts need a hand sometimes
		Signal(FindTask(NULL), 1 << ethdrv->sigReceive.sig);
	}

	// Only return FALSE if necessary to stop the process and exit
	return TRUE ;
}