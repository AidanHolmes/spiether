/*
 *  SPI NET ENC28J60 device driver for K1208/Amiga 1200
 *  SPIETHER SPIder device driver for Amgias with clockports
 *
 *  Copyright (C) 2018 Mike Stirling
 *  Changes 2026 by Aidan Holmes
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
#include <exec/errors.h>
#include <exec/interrupts.h>
#include <exec/types.h>

#include <dos/dos.h>
#include <dos/dostags.h>

#include <libraries/expansion.h>

#include <proto/exec.h>
#include <proto/expansion.h>
#include <proto/dos.h>

#include <hardware/custom.h>
#include <hardware/intbits.h>

#include <stdio.h>

#include "nic.h"
#include "spi.h"
#include "config_file.h"
#include "timing.h"
#include "debug.h"

/*! Returns the minimum of two values */
#define MIN(a,b)			((a) < (b) ? (a) : (b))

/*! Returns the maximum of two values */
#define MAX(a,b)			((a) > (b) ? (a) : (b))

static void dump_packet(const UBYTE *buf, unsigned int length)
{
	unsigned int n, m;
	const UBYTE *ptr;

	for (n = 0; n < length; n+=16) {
		ptr = &buf[n];
		for (m = 0; m < MIN(16, length - n); m++) {
			printf("%02x ", ptr[m]);
		}
		for ( ; m < 16; m++) {
			printf("   ");
		}
		for (m = 0; m < MIN(16, length - n); m++) {
			printf("%c", (ptr[m] > 31) ? ptr[m] : '.');
		}
		printf("\n");
	}
}

int main(void)
{
	LONG signal;
	struct ExecBase *SysBase = *(struct ExecBase**)4ul;
	struct ClockportConfig config;

	DebugInit(DEBUG_LEVEL);
	/* Open libraries */
	DOSBase = (void*)OpenLibrary("dos.library", 37);
	if (DOSBase == NULL) {
		D(DebugPrint(ERROR_LEVEL,"dos.library not found\n"));
		goto error;
	}

	/* Allocate signal bit */
	signal = AllocSignal(-1);
	if (signal < 0) {
		D(DebugPrint(ERROR_LEVEL, "Failed to allocate signal bit\n"));
		goto error;
	}
	D(DebugPrint(DEBUG_LEVEL,"Allocated signal %d\n", signal));

	/* Initialise hardware */
	
	read_and_parse_config_file(&config);
	if (spi_initialize(&config, signal) < 0){
		D(DebugPrint(ERROR_LEVEL, "Cannot initialise SPI\n"));
		goto error;
	}
	spi_set_speed(SPI_SPEED_SLOW);
	spi_reset_interrupt(); // reset interrupt
	if (nic_init() != 0){
		D(DebugPrint(ERROR_LEVEL, "Failed to initialise NIC\n"));
		goto error;
	}

	while (1) {
		int len;
		ULONG sigs;
		static UBYTE rxbuf[1500];

		/* Wait for interrupt.  This can occur for events other than ethernet so we may
		 * not always receive a packet */
		sigs = Wait(SIGBREAKF_CTRL_C | (1ul << signal));
		if (sigs & SIGBREAKF_CTRL_C) {
			break;
		}

		do {
			len = nic_recv(rxbuf, sizeof(rxbuf));
			if (len >= 0) {
				D(DebugPrint(DEBUG_LEVEL,"RX %u bytes:\n", len));
				dump_packet(rxbuf, len);

				rxbuf[0] = rxbuf[6];
				rxbuf[1] = rxbuf[7];
				rxbuf[2] = rxbuf[8];
				rxbuf[3] = rxbuf[9];
				rxbuf[4] = rxbuf[10];
				rxbuf[5] = rxbuf[11];
				nic_get_mac_address(&rxbuf[6]);
				nic_send(rxbuf, len);
			}
		} while (len >= 0);
		spi_reset_interrupt(); // reset interrupt
	}

error:
	D(DebugPrint(DEBUG_LEVEL,"Cleaning up\n"));
	spi_shutdown();
	FreeSignal(signal);
	if (DOSBase) {
		CloseLibrary((struct Library*)DOSBase);
	}
	return 0;
}
