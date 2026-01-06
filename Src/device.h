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
#ifndef __DEVTREELIBRARY_H
#define __DEVTREELIBRARY_H

#include <exec/types.h>
#include <devices/newstyle.h>
#include "libdev.h"

typedef BOOL (*FnSigHandler)(struct LibDevBase *base);
struct SignalHandler;
struct SignalHandler{
	struct SignalHandler *next;
	BYTE sig;
	FnSigHandler fn;
};

struct SignalHandlers {
	ULONG siglist;	
	struct SignalHandler *first;
};

// Functions for initialisation of working process
// These must be implemented by driver and inline for efficiency!
BOOL initMainProcess(struct LibDevBase *base, struct SignalHandlers *sigs);
void exitMainProcess(struct LibDevBase *base);
BOOL deviceBeginIO(struct LibDevBase *base, struct IORequest *ior);
BOOL deviceOpen(struct LibDevBase *base, ULONG unit, ULONG flags, struct IORequest *ior);
void deviceClose(struct LibDevBase *base, struct IORequest *ior);

// Functions to handle messages and events
// These must be implemented by driver !
BOOL msgHandler(struct LibDevBase *base);
BOOL idleHandler(struct LibDevBase *base);
BOOL termHandler(struct LibDevBase *base);
BOOL interruptHandler(struct LibDevBase *base);

// Signal handler management
void addSignalHandler(struct SignalHandlers *handler, struct SignalHandler *new);

// Handy calls to handle IO ------------------------------------------------------

// Reply and complete an IO request. Will remove and clear from in-progress processing
void replyIO(struct LibDevBase *base, struct IORequest *std);

// Stop all waiting and in-progress IO. Set err for all waiting (doesn't apply to in-progress)
void abortIO(struct LibDevBase *base, struct IORequest *ior, BYTE err);

// Stop all waiting and in-progress IO. Set err for all waiting (doesn't apply to in-progress)
void abortAllIO(struct LibDevBase *base, BYTE err);

// check queue for next IO or NULL if none. Note that this doesn't assign as in-progress (use setInProgressIO)
struct IORequest *getNextIO(struct LibDevBase *base);

// returns TRUE if the pending IO queue has something waiting
BOOL hasIOWaiting(struct LibDevBase *base);

// assign an IO request as in-progress. This is important to manage IO aborts
BOOL setInProgressIO(struct LibDevBase *base, struct IORequest *std);

// clear any in-progress IO - this will not reply. Returns reference to cleared IO or NULL if there was none
struct IORequest *clearInProgressIO(struct LibDevBase *base);

// get the handle of any in progress IO
struct IORequest* getInProgressIO(struct LibDevBase *base);

// If returning TRUE then the current IO process should be aborted. 
// In progres IO will need special consideration to reset any hardware and cleanly stop. 
BOOL shouldAbortInProgressIO(struct LibDevBase *base);

// IORs for client interrupt handling. Adds to base and can be used within driver to callback the client
// TO DO: change this to an IO queue feature
void addClientInterrupt(struct LibDevBase *base, struct IORequest *ior);

// Remove IOR callback interrupt
// TO DO: change this to an IO queue feature
void removeClientInterrupt(struct LibDevBase *base, struct IORequest *ior);

struct LibDevBase* __saveds __asm libdev_initalise(register __a6 struct LibDevBase *base) ;
int __saveds __asm libdev_device_open(register __a6 struct LibDevBase *base, register __d0 ULONG unit, register __d1 ULONG flags, register __a1 struct IORequest *ior);
void __saveds __asm libdev_cleanup(register __a6 struct LibDevBase *base);
void __saveds __asm beginio(register __a6 struct LibDevBase *base, register __a1 struct IORequest *ior);
void __saveds __asm abortio(register __a6 struct LibDevBase *base, register __a1 struct IORequest *ior);

#endif