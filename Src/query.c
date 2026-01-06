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
#include <exec/devices.h>
#include <devices/serial.h>
#include <proto/exec.h>
#include <exec/exec.h>
#include <exec/errors.h>
#include <stdio.h>
#include <devices/scsidisk.h>
#include <devices/trackdisk.h>
#include <string.h>
#include <proto/timer.h>
#include <devices/timer.h>
#include <stdlib.h>
#include <devices/sana2.h>

#define MAC_TO_STR(err) err: return #err; break

#define NSCMD_DEVICEQUERY 0x4000
#define NSCMD_TD_READ64	   0xc000
#define NSCMD_TD_WRITE64   0xc001
#define     NSDEVTYPE_TRACKDISK     5
struct NSDeviceQueryResult
{
    /*
    ** Standard information
    */
    ULONG   DevQueryFormat;         /* this is type 0               */
    ULONG   SizeAvailable;          /* bytes available              */
 
    /*
    ** Common information (READ ONLY!)
    */
    UWORD   DeviceType;             /* what the device does         */
    UWORD   DeviceSubType;          /* depends on the main type     */
    UWORD   *SupportedCommands;     /* 0 terminated list of cmd's   */
 
    /* May be extended in the future! Check SizeAvailable! */
};

char *errorToStr(LONG error)
{
	switch(error){
		case MAC_TO_STR(IOERR_OPENFAIL) ;
		case MAC_TO_STR(IOERR_ABORTED) ;
		case MAC_TO_STR(IOERR_NOCMD) ;
		case MAC_TO_STR(IOERR_BADLENGTH) ;
		case MAC_TO_STR(IOERR_UNITBUSY) ;
		case MAC_TO_STR(IOERR_SELFTEST) ;
		/*
		case MAC_TO_STR(TDERR_NotSpecified) ;
		case MAC_TO_STR(TDERR_NoSecHdr) ;
		case MAC_TO_STR(TDERR_BadSecPreamble) ;
		case MAC_TO_STR(TDERR_BadSecID) ;
		case MAC_TO_STR(TDERR_BadHdrSum) ;
		case MAC_TO_STR(TDERR_BadSecSum) ;
		case MAC_TO_STR(TDERR_TooFewSecs) ;
		case MAC_TO_STR(TDERR_BadSecHdr) ;
		case MAC_TO_STR(TDERR_SeekError) ;
		case MAC_TO_STR(TDERR_PostReset) ;
		case MAC_TO_STR(TDERR_WriteProt) ;
		case MAC_TO_STR(TDERR_DiskChanged) ;
		case MAC_TO_STR(TDERR_NoMem) ;
		case MAC_TO_STR(TDERR_BadUnitNum) ;
		case MAC_TO_STR(TDERR_DriveInUse) ;
		case MAC_TO_STR(HFERR_SelfUnit) ;
		case MAC_TO_STR(HFERR_DMA) ;
		case MAC_TO_STR(HFERR_Phase) ;
		case MAC_TO_STR(HFERR_Parity) ;
		case MAC_TO_STR(HFERR_SelTimeout) ;
		case MAC_TO_STR(HFERR_BadStatus) ;
		case MAC_TO_STR(HFERR_NoBoard) ;
		*/
		case MAC_TO_STR(S2ERR_NO_ERROR) ;     
		case MAC_TO_STR(S2ERR_NO_RESOURCES) ; 
		case MAC_TO_STR(S2ERR_BAD_ARGUMENT) ; 
		case MAC_TO_STR(S2ERR_BAD_STATE) ;    
		case MAC_TO_STR(S2ERR_BAD_ADDRESS) ;  
		case MAC_TO_STR(S2ERR_MTU_EXCEEDED) ; 
		case MAC_TO_STR(S2ERR_NOT_SUPPORTED) ;
		case MAC_TO_STR(S2ERR_SOFTWARE) ;     
		case MAC_TO_STR(S2ERR_OUTOFSERVICE) ; 
		case MAC_TO_STR(S2ERR_TX_FAILURE) ;   
		default:
			break;
	}
	return "Unknown error" ;
}

char *cmdToStr(UWORD cmdid)
{
	switch(cmdid){
		case MAC_TO_STR(NSCMD_DEVICEQUERY) ;
		case MAC_TO_STR(CMD_RESET) ;
		case MAC_TO_STR(CMD_READ) ;
		case MAC_TO_STR(CMD_WRITE) ;
		case MAC_TO_STR(CMD_UPDATE) ;
		case MAC_TO_STR(CMD_CLEAR) ;
		case MAC_TO_STR(CMD_STOP) ;
		case MAC_TO_STR(CMD_START) ;
		case MAC_TO_STR(CMD_FLUSH) ;
		/*
		case MAC_TO_STR(NSCMD_TD_READ64) ;
		case MAC_TO_STR(NSCMD_TD_WRITE64) ;
		case MAC_TO_STR(HD_SCSICMD) ;
		case MAC_TO_STR(TD_MOTOR) ;
		case MAC_TO_STR(TD_SEEK) ;
		case MAC_TO_STR(TD_FORMAT) ;
		case MAC_TO_STR(TD_REMOVE) ;
		case MAC_TO_STR(TD_RAWREAD) ;
		case MAC_TO_STR(TD_RAWWRITE) ;
		case MAC_TO_STR(TD_GETNUMTRACKS) ;
		case MAC_TO_STR(TD_CHANGENUM) ;
		case MAC_TO_STR(TD_CHANGESTATE) ;
		case MAC_TO_STR(TD_PROTSTATUS) ;
		case MAC_TO_STR(TD_GETDRIVETYPE) ;
		case MAC_TO_STR(TD_ADDCHANGEINT) ;
		case MAC_TO_STR(TD_REMCHANGEINT) ;
		case MAC_TO_STR(TD_GETGEOMETRY) ;
		case MAC_TO_STR(TD_EJECT) ;
		case MAC_TO_STR(TD_LASTCOMM) ;
		case MAC_TO_STR(ETD_READ) ;
		case MAC_TO_STR(ETD_WRITE) ;
		case MAC_TO_STR(ETD_UPDATE) ;
		case MAC_TO_STR(ETD_MOTOR) ;
		case MAC_TO_STR(ETD_SEEK) ;
		case MAC_TO_STR(ETD_FORMAT) ;
		case MAC_TO_STR(ETD_CLEAR) ;
		case MAC_TO_STR(ETD_RAWREAD) ;
		case MAC_TO_STR(ETD_RAWWRITE) ;
		*/
		case MAC_TO_STR(S2_DEVICEQUERY) ;
		case MAC_TO_STR(S2_GETSTATIONADDRESS) ;
		case MAC_TO_STR(S2_CONFIGINTERFACE) ;
		case MAC_TO_STR(S2_ADDMULTICASTADDRESS) ;
		case MAC_TO_STR(S2_DELMULTICASTADDRESS) ;
		case MAC_TO_STR(S2_MULTICAST) ;
		case MAC_TO_STR(S2_BROADCAST) ;          
		case MAC_TO_STR(S2_TRACKTYPE) ;          
		case MAC_TO_STR(S2_UNTRACKTYPE) ;        
		case MAC_TO_STR(S2_GETTYPESTATS) ;       
		case MAC_TO_STR(S2_GETSPECIALSTATS) ;    
		case MAC_TO_STR(S2_GETGLOBALSTATS) ;     
		case MAC_TO_STR(S2_ONEVENT) ;
		case MAC_TO_STR(S2_READORPHAN) ;         
		case MAC_TO_STR(S2_ONLINE) ;
		case MAC_TO_STR(S2_OFFLINE) ;
		case MAC_TO_STR(S2_ADDMULTICASTADDRESSES) ;
		case MAC_TO_STR(S2_DELMULTICASTADDRESSES) ;
		case MAC_TO_STR(S2_GETPEERADDRESS) ;        
		case MAC_TO_STR(S2_GETDNSADDRESS) ;         
		case MAC_TO_STR(S2_GETEXTENDEDGLOBALSTATS) ;
		case MAC_TO_STR(S2_CONNECT) ;               
		case MAC_TO_STR(S2_DISCONNECT) ;            
		case MAC_TO_STR(S2_SAMPLE_THROUGHPUT) ;     
		default:
			break;
	}
	return "Unknown command" ;
}

void printError(struct IORequest *ior, LONG error)
{
	switch(error){
		case IOERR_NOCMD:
			printf("%s not supported for this device\n", cmdToStr(ior->io_Command)) ;
			break;
		default:
			printf("%s error executing request. Error (%d) %s\n", cmdToStr(ior->io_Command), error, errorToStr(error)) ;
			break;
	}
}

void configureInterface(struct IOSana2Req *ior, UBYTE *mac)
{
	LONG error;
	
	ior->ios2_Req.io_Command = S2_CONFIGINTERFACE;
	memcpy(ior->ios2_SrcAddr, mac, 6);
	SendIO((struct IORequest *)ior);
	error = WaitIO((struct IORequest*)ior);
	if (error == 0){
		printf("configureInterface: command completed ok\n");
	}else{
		printf("S2_CONFIGINTERFACE: failed ");
		printError((struct IORequest*)ior, error);
	}
}

void offline(struct IOSana2Req *ior)
{
	LONG error;
	
	ior->ios2_Req.io_Command = S2_OFFLINE;
	error = DoIO((struct IORequest *)ior);
	if (error == 0){
		printf("offline: command completed ok\n");
	}else{
		printf("S2_OFFLINE: failed ");
		printError((struct IORequest*)ior, error);
	}
}

void online(struct IOSana2Req *ior)
{
	LONG error;
	
	ior->ios2_Req.io_Command = S2_ONLINE;
	error = DoIO((struct IORequest *)ior);
	if (error == 0){
		printf("online: command completed ok\n");
	}else{
		printf("S2_ONLINE: failed ");
		printError((struct IORequest*)ior, error);
	}
}

void onevent(struct IOSana2Req *ior, ULONG events)
{
	LONG error;
	
	ior->ios2_Req.io_Command = S2_ONEVENT;
	ior->ios2_WireError = events ;
	SendIO((struct IORequest *)ior);
	error = WaitIO((struct IORequest*)ior);
	if (error == 0){
		printf("S2_ONEVENT: triggered with flags 0x%08X, online flag %c offline flag %c\n", ior->ios2_WireError, (ior->ios2_WireError & S2EVENT_ONLINE)?'Y':'N', (ior->ios2_WireError & S2EVENT_OFFLINE)?'Y':'N');
	}else{
		printf("S2_ONEVENT: failed ");
		printError((struct IORequest*)ior, error);
	}
}

void main(int argc, char **argv)
{
    struct IOSana2Req *ior;
    struct MsgPort *messagePort;
	char *deviceName ;
	ULONG blkSize;
	ULONG i=0;
	UBYTE mac[] = {0x02,0x67,0xA7,0x95, 0x31, 0x9f};

	if (argc >= 2){
		deviceName = argv[1];
	}else{
		printf("No arguments found. Provide name of device\n") ;
		return ;
	}
	
	if (argc >= 3){
		i = atoi(argv[2]);
	}
	
    if (messagePort = CreateMsgPort()){
        if (ior = (struct IOSana2Req *) CreateIORequest(messagePort, sizeof(struct IOSana2Req)+128)) // Add 128 for new style devices
        {

			if (OpenDevice(deviceName,i,(struct IORequest*)ior,0) == 0){
				printf("Opened device %s on unit %u\n", deviceName, i) ;
				
				configureInterface(ior, mac);
				onevent(ior, S2EVENT_ONLINE);
				
				CloseDevice((struct IORequest *)ior);
			}else{
				printf("Could not open %s on unit %u\n", deviceName, i);
			}

            DeleteIORequest((struct IORequest *)ior);
        }else{
			printf("Could not create IO request\n") ;
			
		}
        DeleteMsgPort(messagePort);
    }else{
		printf("Could not create port\n") ;
	}
}
