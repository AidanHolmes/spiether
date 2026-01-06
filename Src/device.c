/* Copyright 2026 Aidan Holmes

# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at

# http://www.apache.org/licenses/LICENSE-2.0

# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.
*/

#include "device.h"
#include "debug.h"
#include "timing.h"
#include <dos/dos.h>
#include <proto/dos.h>
#include <exec/types.h>
#include <exec/nodes.h>
#include <exec/memory.h>
#include <exec/libraries.h>
#include <exec/execbase.h>
#include <exec/io.h>
#include <exec/errors.h>
#include <libraries/dos.h>
#include <dos/dostags.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/cardres.h>
#include <resources/card.h>
#include <dos.h>
#include <string.h>

struct InitProcessMessage {
	struct Message _msg;
	ULONG devbase;
};

extern struct ExecBase *SysBase;

// Main process loop
void __saveds cmdHandler(void);

// standard List reset call without needing later NDK and libs
static void _resetList(struct List *l)
{
	l->lh_Tail = NULL;
	l->lh_Head = (struct Node *)&l->lh_Tail;
	l->lh_TailPred = (struct Node *)&l->lh_Head;
}

static BYTE nsdDeviceQuery(struct LibDevBase *base, struct IORequest *ior)
{
	struct NSDeviceQueryResult *nsd;
	struct IOStdReq *stdreq;
	
	if (ior->io_Message.mn_Length < sizeof(struct IOStdReq)){
		return IOERR_BADLENGTH ;
	}
	stdreq = (struct IOStdReq*)ior ;
	
	if (!base->supportedCmds){
		return IOERR_NOCMD;
	}
	
	if (stdreq->io_Length < sizeof(struct NSDeviceQueryResult) || !stdreq->io_Data){
		// Data buffer to small or null
		return IOERR_BADLENGTH ;
	}else{
		nsd = (struct NSDeviceQueryResult*)stdreq->io_Data ;
		nsd->nsdqr_DevQueryFormat = 0;
		nsd->nsdqr_SizeAvailable = sizeof(struct NSDeviceQueryResult) ;
		nsd->nsdqr_SupportedCommands = base->supportedCmds ;
		nsd->nsdqr_DeviceType = base->deviceType;
		nsd->nsdqr_DeviceSubType = 0;
	}
	
	return 0 ; // No error
}

void addClientInterrupt(struct LibDevBase *base, struct IORequest *ior)
{
	if (ior == NULL) return ;
	Forbid();
	ior->io_Message.mn_Node.ln_Type = NT_MESSAGE;
	ior->io_Flags &= ~IOF_QUICK;
	ior->io_Error = 0;
	D(DebugPrint(DEBUG_LEVEL, "addClientInterrupt: Adding client interrupt handler ----------------------------------------\n"));
	AddTail(&base->clientInterrupts, &ior->io_Message.mn_Node) ;
	Permit();
}

void removeClientInterrupt(struct LibDevBase *base, struct IORequest *ior)
{
	struct IORequest * req;
	if (ior == NULL) return ;
	
	Forbid();
	
	// Check interrupt IOR is in the list and then reply to close and remove
	for (req = (struct IORequest *)&base->clientInterrupts.lh_Head; req->io_Message.mn_Node.ln_Succ != NULL; req = (struct IORequest *)req->io_Message.mn_Node.ln_Succ){		
		if (ior == req){ // Address comparison
			D(DebugPrint(DEBUG_LEVEL, "removeClientInterrupt: replying and removing %p\n", ior));
			ReplyMsg(&req->io_Message);
			Remove((struct Node*)req);
		}
	}
	Permit() ;
}

// Signal Handling
static void initSignalHanders(struct SignalHandlers *h)
{
	memset (h, 0, sizeof(struct SignalHandlers));
}

void addSignalHandler(struct SignalHandlers *handler, struct SignalHandler *new)
{
	struct SignalHandler *h ;
	
	handler->siglist |= (1 << new->sig);
	
	if (!handler->first){
		handler->first = new;
	}else{
		for (h = handler->first; h->next; h=h->next);
		h->next = new;
	}
	new->next = NULL;
}

int __saveds __asm libdev_device_open(register __a6 struct LibDevBase *base, register __d0 ULONG unit, register __d1 ULONG flags, register __a1 struct IORequest *ior)
{
	if (!deviceOpen(base, unit, flags, ior)){
		return 1;
	}
	// returns 0 for success and 1 for failure
	return 0;
}

void __saveds __asm libdev_device_close(register __a6 struct LibDevBase *base, register __a1 struct IORequest *ior)
{
	deviceClose(base, ior);
}

struct LibDevBase* __saveds __asm libdev_initalise(register __a6 struct LibDevBase *base)
{
	struct Library *DOSBase = NULL;
	struct InitProcessMessage initmes ;
	BOOL success = FALSE;
	
	SysBase = *(struct ExecBase **)4;
	
	initmes._msg.mn_ReplyPort = NULL ;
	base->libData = NULL ;
	base->drvProc = NULL ;
	base->drvPort = NULL ;
	base->timer = NULL ;
	base->idle_sec = 1;
	base->idle_microsec = 0;
	base->sigTerm = -1;	
	base->supportedCmds = NULL;
	base->deviceType = NSDEVTYPE_UNKNOWN ;
	_resetList(&base->clientInterrupts);
	base->dosbase = DOSBase = (struct Library*)OpenLibrary("dos.library", 36);
	if (!DOSBase){
		goto end;
	}
	
	D(DebugPrint(DEBUG_LEVEL,"libdev_initalise called\n"));
	
	initmes._msg.mn_ReplyPort = CreateMsgPort();
	if (!initmes._msg.mn_ReplyPort){
		D(DebugPrint(DEBUG_LEVEL,"libdev_initalise failed to create message port\n"));
		goto end;
	}
	
	InitSemaphore(&base->accessIoSem);
	
	base->drvProc = CreateNewProcTags(NP_Entry, cmdHandler,
                                 NP_StackSize, 4096,
                                 NP_Name, LIBDEVNAME,
								 NP_Priority, 50,
                                 TAG_DONE); // TO DO - switch to running as a task
	if (base->drvProc == NULL){
		D(DebugPrint(DEBUG_LEVEL,"libdev_initalise failed to create work process\n"));
		goto end;
	}
		
	// Send the startup message with the library base pointer
	initmes._msg.mn_Length = sizeof(struct InitProcessMessage) - 
						sizeof (struct Message);

	initmes._msg.mn_Node.ln_Type = NT_MESSAGE;
	initmes.devbase = (ULONG)base;
	PutMsg(&base->drvProc->pr_MsgPort, (struct Message *)&initmes);
	WaitPort(initmes._msg.mn_ReplyPort);

	DeleteMsgPort(initmes._msg.mn_ReplyPort);
	initmes._msg.mn_ReplyPort = NULL;
	if (base->drvPort == NULL){ // cmdHandler allocates this
		D(DebugPrint(DEBUG_LEVEL,"libdev_initalise something went wrong with work process initialisation\n"));
		goto end;
	};

	success = TRUE ;
end:
	if (!success){
		if (initmes._msg.mn_ReplyPort){
			DeleteMsgPort(initmes._msg.mn_ReplyPort);
		}
		if (base->drvProc){
			Signal(&base->drvProc->pr_Task, 1 << base->sigTerm); 
			base->drvProc = NULL ;
		}
		if (base->dosbase){
			CloseLibrary((struct Library*)base->dosbase) ;
			base->dosbase = NULL;
		}
		if (base->libData){
			FreeVec(base->libData);
			base->libData = NULL ;
		}
		
		base = NULL;
	}
	
	return base;
}

void __inline __saveds __asm libdev_cleanup(register __a6 struct LibDevBase *base)
{
	
	if (base->drvProc){
		Signal(&base->drvProc->pr_Task, 1 << base->sigTerm); 
		base->drvProc = NULL ;
	}
	if (base->dosbase){
		CloseLibrary((struct Library*)base->dosbase) ;
		base->dosbase = NULL;
	}
}

void __inline __saveds __asm beginio(register __a6 struct LibDevBase *base, register __a1 struct IORequest *ior)
{
	BOOL reply = TRUE ;
	
	ior->io_Error = 0;

	D(DebugPrint(DEBUG_LEVEL,"beginio: Received command 0x%02X, IO is QUICK %s, ior %p\n", ior->io_Command, (ior->io_Flags & IOF_QUICK)?"Y":"N", ior));
	if (!deviceBeginIO(base, ior)){
		switch(ior->io_Command) 
		{
			/* Add any unsupported here for faster response to user */
			case CMD_INVALID:
				ior->io_Error = IOERR_NOCMD;
				((struct IOStdReq *)(ior))->io_Actual = 0 ;
				break;
			case NSCMD_DEVICEQUERY:
				ior->io_Error = nsdDeviceQuery(base,ior);
				break;
			default: // Passthrough all remaining commands to main process - remove quick flag
				ior->io_Flags &= ~IOF_QUICK; 
				ObtainSemaphore(&base->accessIoSem);
				PutMsg(base->drvPort, &ior->io_Message); 
				ReleaseSemaphore(&base->accessIoSem);
				reply = FALSE;
				break;
		}
		if (reply){
			if (ior->io_Flags & IOF_QUICK){
				ior->io_Message.mn_Node.ln_Type = NT_REPLYMSG;
			}else{
				ReplyMsg(&ior->io_Message);
			}
		}
	}
}

void __inline __saveds __asm abortio(register __a6 struct LibDevBase *base, register __a1 struct IORequest *ior)
{
	//struct Node *n = NULL ;
	
	D(DebugPrint(DEBUG_LEVEL,"AbortIO for ior %p\n", ior));
	ObtainSemaphore(&base->accessIoSem);
	
	if (ior == base->ioInProgress){
		D(DebugPrint(DEBUG_LEVEL,"AbortIO request for in progress %p\n", ior));
		base->abortInProgress = TRUE ;
	}else{
		Remove((struct Node*)ior); // remove from queue
		replyIO(base,ior);
	}
	ReleaseSemaphore(&base->accessIoSem);
}

struct IORequest* getInProgressIO(struct LibDevBase *base)
{
	return base->ioInProgress;
}

struct IORequest* clearInProgressIO(struct LibDevBase *base)
{
	struct IORequest *ior = base->ioInProgress;
	
	base->abortInProgress = FALSE; // reset the flag if set
	base->ioInProgress = NULL ;
	
	return ior;
}

BOOL shouldAbortInProgressIO(struct LibDevBase *base)
{
	return base->abortInProgress;
}

BOOL setInProgressIO(struct LibDevBase *base, struct IORequest *std)
{
	if (base->ioInProgress && std != base->ioInProgress){
		return FALSE ; // already have a job in progress - should be aborted to stop
	}else{
		base->ioInProgress = std ;
		base->abortInProgress = FALSE ; // reset the flag 
	}
	return TRUE;
}

BOOL hasIOWaiting(struct LibDevBase *base)
{
	return (BOOL)((IsListEmpty(&base->drvPort->mp_MsgList)?FALSE:TRUE) || getInProgressIO(base) != NULL) ;
}

__inline void replyIO(struct LibDevBase *base, struct IORequest *ior)
{
	if (ior == base->ioInProgress){
		// reply completes this request
		base->ioInProgress = NULL ;
		base->abortInProgress = FALSE ; // reset a flagged abort request
	}
	D(DebugPrint(DEBUG_LEVEL,"replyIO: IOR %p command %d, error %u\n", ior, ior->io_Command, ior->io_Error));

	if (ior->io_Flags & IOF_QUICK){
		ior->io_Message.mn_Node.ln_Type = NT_REPLYMSG;
	}else{
		ReplyMsg((struct Message *)ior);
	}
}

void abortIO(struct LibDevBase *base, struct IORequest *ior, BYTE err)
{
	ior->io_Error = err;
	if (ior == base->ioInProgress){
		D(DebugPrint(DEBUG_LEVEL,"Flagging an abort for in-progress IO %p\n", ior));
		base->abortInProgress = TRUE ;
	}else{
		D(DebugPrint(DEBUG_LEVEL,"Aborting IO %p\n", ior));
		replyIO(base, ior);
	}
}

void abortAllIO(struct LibDevBase *base, BYTE err)
{
	struct IORequest *ior = NULL ;
	
	D(DebugPrint(DEBUG_LEVEL,"Aborting all pending IO...\n"));

	ObtainSemaphore(&base->accessIoSem);
	while((ior=(struct IORequest*)GetMsg(base->drvPort))){
		abortIO(base,ior, err);
	}
	ReleaseSemaphore(&base->accessIoSem);
}

__inline struct IORequest *getNextIO(struct LibDevBase *base)
{
	struct IORequest *retio ;
	ObtainSemaphore(&base->accessIoSem);
	retio = (struct IORequest *)GetMsg(base->drvPort);
	ReleaseSemaphore(&base->accessIoSem);
	
	return retio;
}

void __saveds cmdHandler(void)
{
	struct LibDevBase *base ;
	struct SignalHandlers sighandler;
	struct SignalHandler sigTerm = {NULL, -1, termHandler};
	struct SignalHandler sigProc = {NULL, -1, msgHandler};
	struct SignalHandler sigIdle = {NULL, -2, idleHandler};
	struct SignalHandler *h ;

    struct Process *proc;   
    struct InitProcessMessage *msg;
	BOOL bTerminate = FALSE, bSetupOK = FALSE;
	ULONG sigs = 0;
	
	// initialise the main signal hander object. This can hold
	// all signal handlers for the main loop
	initSignalHanders(&sighandler);
	
	D(DebugPrint(DEBUG_LEVEL,"cmdHandler startup\n"));
    proc = (struct Process *)FindTask((char *)NULL);
	
	// Wait for the startup message to synchronise and update base
    while((msg = (struct InitProcessMessage *)GetMsg(&proc->pr_MsgPort)) == NULL) {
        WaitPort(&proc->pr_MsgPort);
	}
	
	base = (struct LibDevBase*)msg->devbase;
	
	if (!(base->timer = openTimer())){
		D(DebugPrint(DEBUG_LEVEL,"cmdHandler: failed to create timer. Exiting...\n"));
		goto confirmstartup;
	}

	base->sigTerm = AllocSignal(-1);
	if (base->sigTerm < 0){
		D(DebugPrint(DEBUG_LEVEL,"cmdHandler: failed to allocate terminate signal. Exiting...\n"));
		goto confirmstartup; // reply to startup code with no devPort to kill everything
	}
	sigTerm.sig = base->sigTerm ;

	// Add this one first ahead of all other handlers
	addSignalHandler(&sighandler, &sigTerm);
	
	// Setup message port to handle new messages
	if (!(base->drvPort = CreateMsgPort())){
		D(DebugPrint(DEBUG_LEVEL,"cmdHandler: creation of message port failed\n"));
		goto confirmstartup;
	}
	sigProc.sig = base->drvPort->mp_SigBit;
	
	D(DebugPrint(DEBUG_LEVEL,"cmdHandler: initMainProcess...\n"));
	if(!initMainProcess(base, &sighandler)){
		D(DebugPrint(DEBUG_LEVEL,"cmdHandler: initMainProcess failed\n"));
		goto confirmstartup;
	}
		
	// in order of importance
	addSignalHandler(&sighandler, &sigProc);
	addSignalHandler(&sighandler, &sigIdle);
	
	bSetupOK = TRUE;

confirmstartup:
	ReplyMsg((struct Message *)msg); // sync with creation process
	if (!bSetupOK){
		D(DebugPrint(DEBUG_LEVEL,"cmdHandler: failed to complete setup. Exiting...\n"));
		goto terminate;
	}

	D(DebugPrint(DEBUG_LEVEL,"cmdHandler: event loop starting...\n"));
	while(!bTerminate){
		sigs = 0;
		// Reset idle timer on each loop.
		setTimer(base->timer, base->idle_sec, base->idle_microsec);
		if (hasIOWaiting(base)){
			// Fake new signal to process next IO - do it like this 
			// so any other signals received are also processed in the waitTo call
			D(DebugPrint(DEBUG_LEVEL,"cmdHandler: More waiting IO\n"));
			//Signal((struct Task*)proc, 1 << sigProc.sig); // removed for - 1.7
			sigs = 1 << sigProc.sig; // set artifically - 1.7
		}
		
		if (!sigs){
			// Wait on all registered signals. Wake up if no signal received through idle monitor
			sigs = waitTO(base->timer, sighandler.siglist);
		}
		
		for (h=sighandler.first; h; h=h->next){
			// Signals with -1 haven't been allocated (disabled) and -2 is special for the idle timer which fires if no asserted signals from waitTO
			if (h->sig != -1 && ((h->sig == -2 && sigs == 0) || ((sigs & (1 << h->sig)) == (1 << h->sig)))){
				if (!h->fn(base)){
					bTerminate=TRUE;
					break; 
				}
			}
		}
	}
	
terminate:
	D(DebugPrint(DEBUG_LEVEL,"Exiting driver command handler\n")) ;
	if (base->sigTerm >= 0){
		FreeSignal(base->sigTerm) ;
		base->sigTerm = -1;
	}
	if (base->drvPort){
		DeleteMsgPort(base->drvPort);
		base->drvPort = NULL ;
	}
	if (base->timer){
		timerCloseTimer(base->timer);
		base->timer = NULL;
	}
	
	exitMainProcess(base);
	
	return ;
}

/*
	termHandler is called to kill the driver process and unload
	the driver from memory. Clean up activity can happen here if necessary, but shouldn't take too long
	as the rest of the driver is unloading. 
	Return FALSE to stop the driver (don't change otherwise driver process stays running)
*/
BOOL termHandler(struct LibDevBase *base)
{
	// Request to terminate, just return FALSE
	return FALSE ;
}