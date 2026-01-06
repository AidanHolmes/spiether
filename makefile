AMINETNAME = SPIEther
DEVICENAME = spiether
# Version - these values are mastered here and overwrite the generated values in makefiles for Debug and Release
LIBDEVMAJOR = 1
LIBDEVMINOR = 2
LIBDEVDATE = "09.12.2025"
LIBDEVNAME = $(DEVICENAME).device

LHADIR = $(AMINETNAME)
RELEASEDIR = Release
DEBUGDIR = Debug
RELEASE = $(RELEASEDIR)/makefile
DEBUG = $(DEBUGDIR)/makefile

# optimised and release version
#optdepth
# defines the maximum depth of function calls to be Mined. The
# range is 0 to 6, and the default value is 3.
PRODCOPTS = DEFINE=DEBUG_SERIAL NOSTACKCHECK OPTIMIZE Optimizerinline OptimizerInLocal OptimizerLoop OptimizerComplexity=30 OptimizerGlobal OptimizerDepth=6 OptimizerTime OptimizerSchedule OptimizerPeephole PARAMETERS=stack

# debug version build options
DBGCOPTS = DEFINE=_DEBUG DEFINE=DEBUG_SERIAL debug=full NOSTACKCHECK

all: $(RELEASE) $(DEBUG) $(AMINETNAME).lha
	execute <<
		cd $(RELEASEDIR)
		smake LIBDEVMAJOR=$(LIBDEVMAJOR) LIBDEVMINOR=$(LIBDEVMINOR) LIBDEVDATE=$(LIBDEVDATE) LIBDEVNAME=$(LIBDEVNAME) DEVICENAME=$(DEVICENAME)
		cd /
		<
	execute <<
		cd $(DEBUGDIR)
		smake LIBDEVMAJOR=$(LIBDEVMAJOR) LIBDEVMINOR=$(LIBDEVMINOR) LIBDEVDATE=$(LIBDEVDATE) LIBDEVNAME=$(LIBDEVNAME) DEVICENAME=$(DEVICENAME)
		cd /
		<

lib: $(AMINETNAME).lha

install: $(AMINETNAME).lha
	copy $(DEVICENAME)/$(LIBDEVNAME) DEVS:
	
clean:
	execute <<
		cd $(RELEASEDIR)
		smake clean LIBDEVNAME=$(LIBDEVNAME) DEVICENAME=$(DEVICENAME)
		cd /
		<
	execute <<
		cd $(DEBUGDIR)
		smake clean LIBDEVNAME=$(LIBDEVNAME) DEVICENAME=$(DEVICENAME)
		cd /
		<
	delete $(AMINETNAME).lha
	
$(RELEASE): makefile.master makefile
	copy makefile.master $(RELEASE)
	splat -o "^SCOPTS.+\$" "SCOPTS = $(PRODCOPTS)" $(RELEASE)
	splat -o "^DEVICENAME.+\$" "DEVICENAME = $(DEVICENAME)" $(RELEASE)
	splat -o "^LIBDEVMAJOR.+\$" "LIBDEVMAJOR = $(LIBDEVMAJOR)" $(RELEASE)
	splat -o "^LIBDEVMINOR.+\$" "LIBDEVMINOR = $(LIBDEVMINOR)" $(RELEASE)
#	splat -o "^LIBDEVDATE.+\$" "LIBDEVDATE = $(LIBDEVDATE)" $(RELEASE)
	splat -o "^BUILD.+\$" "BUILD = Release" $(RELEASE)
	splat -o "^AMINETNAME.+\$" "AMINETNAME = $(AMINETNAME)" $(RELEASE)
	
$(DEBUG): makefile.master makefile
	copy makefile.master $(DEBUG)
	splat -o "^SCOPTS.+\$" "SCOPTS = $(DBGCOPTS)" $(DEBUG)
	splat -o "^DEVICENAME.+\$" "DEVICENAME = $(DEVICENAME)" $(DEBUG)
	splat -o "^LIBDEVMAJOR.+\$" "LIBDEVMAJOR = $(LIBDEVMAJOR)" $(DEBUG)
	splat -o "^LIBDEVMINOR.+\$" "LIBDEVMINOR = $(LIBDEVMINOR)" $(DEBUG)
#	splat -o "^LIBDEVDATE.+\$" "LIBDEVDATE = $(LIBDEVDATE)" $(DEBUG)
	splat -o "^BUILD.+\$" "BUILD = Debug" $(DEBUG)
	splat -o "^AMINETNAME.+\$" "AMINETNAME = $(AMINETNAME)" $(DEBUG)

$(AMINETNAME).lha: $(RELEASE)
	execute <<
		cd $(RELEASEDIR)
		smake lib LIBDEVMAJOR=$(LIBDEVMAJOR) LIBDEVMINOR=$(LIBDEVMINOR) LIBDEVDATE=$(LIBDEVDATE) LIBDEVNAME=$(LIBDEVNAME) DEVICENAME=$(DEVICENAME)
		cd /
		<
	lha -Qr -xr u $(AMINETNAME).lha $(LHADIR)