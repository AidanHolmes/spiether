# Version 
AMINETNAME = SPIEther
DEVICENAME = spiether
LIBDEVMAJOR = 1
LIBDEVMINOR = 2
LIBDEVDATE = "1.1.2025"

LIBDEVNAME = $(DEVICENAME).device

BUILD = Release
TESTBIN = nic-test

QUERYBIN = query

SPIDERHOME=//lib/spiderdev
SPIDERLIBH=$(SPIDERHOME)/Src
SPIDERLIBBUILD=$(SPIDERHOME)/$(BUILD)/Bin/spiderdev.lib
NDK=//lib/NDK3.2R4
NDK_H=$(NDK)/Include_H
NDKROADSHOW_H=$(NDK)/SANA+RoadshowTCP-IP/include

SRC = /Src/
BIN = Bin/
OBJ = Obj/
OBJSNET = $(OBJ)timing.o $(OBJ)debug.o $(OBJ)enc28j60.o 
OBJSDRV = $(OBJ)libdev.o $(OBJ)device.o $(OBJ)spiether.o 
OBJSBIN = $(OBJ)$(TESTBIN).o

EXTRA_H = IncludeDirectory=$(NDK_H) IncludeDirectory=$(NDKROADSHOW_H) IncludeDirectory=$(SPIDERLIBH)
DEFSTD = DEFINE=LIBDEVMAJOR=$(LIBDEVMAJOR) DEFINE=LIBDEVMINOR=$(LIBDEVMINOR) DEFINE=LIBDEVDATE=$(LIBDEVDATE) DEFINE=LIBDEVNAME="$(LIBDEVNAME)"

# optimised and release version
SCOPTS = DEFINE=DEBUG_SERIAL NOSTACKCHECK OPTIMIZE Optimizerinline OptimizerInLocal OptimizerLoop OptimizerComplexity=30 OptimizerGlobal OptimizerDepth=6 OptimizerTime OptimizerSchedule OptimizerPeephole PARAMETERS=stack
all: $(BIN)$(LIBDEVNAME) $(BIN)$(TESTBIN) $(BIN)$(QUERYBIN)

clean:
   - delete $(OBJ)\#?.o $(OBJ)\#?.asm $(BIN)\#?.lnk $(BIN)\#?.info $(BIN)\#?.map $(BIN)\#?.gst $(BIN)$(LIBDEVNAME) $(BIN)$(TESTBIN) $(BIN)$(QUERYBIN)

install:
	- copy $(BIN)$(LIBDEVNAME) DEVS:Networks
	
lib: $(BIN)$(LIBDEVNAME)
	copy $? /$(DEVICENAME)/$(LIBDEVNAME)

$(BIN)$(LIBDEVNAME): $(OBJSDRV) $(OBJSNET)
	sc link to $@ $(OBJSDRV) $(OBJSNET) Library=$(SPIDERLIBBUILD)
	
$(BIN)$(TESTBIN): $(OBJSNET) $(OBJSBIN)
	sc link to $@ $(OBJSNET) $(OBJSBIN) Library=$(SPIDERLIBBUILD)
	
$(BIN)$(QUERYBIN): $(OBJ)$(QUERYBIN).o
	sc link to $@ $(OBJ)$(QUERYBIN).o
	
.c.o:
	sc $(SCOPTS) $(DEFSTD) $(EXTRA_H) $? ObjectName=$(OBJ)
	
.a.o:
	sc $? ObjectName=$(OBJ)
   
$(OBJ)timing.o: $(SRC)timing.c 

$(OBJ)debug.o: $(SRC)debug.c 

$(OBJ)spiether.o: $(SRC)spiether.c

$(OBJ)libdev.o: $(SRC)libdev.c
 
$(OBJ)device.o: $(SRC)device.c

$(OBJ)enc28j60.o: $(SRC)enc28j60.c

$(OBJ)$(TESTBIN).o: $(SRC)$(TESTBIN).c

$(OBJ)$(QUERYBIN).o: $(SRC)$(QUERYBIN).c