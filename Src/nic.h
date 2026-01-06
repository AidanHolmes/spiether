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

#ifndef NIC_H_
#define NIC_H_

//#include <stdint.h>
#include <exec/types.h>

#define NIC_MACADDR_SIZE		6
//#define NIC_MTU					1518 // Original size from Mike's implementation
#define NIC_MTU					1520 // 4 byte (32bit) wide buffer
#define NIC_BPS					10000000ul

typedef struct {
	UBYTE	dest[NIC_MACADDR_SIZE];
	UBYTE	src[NIC_MACADDR_SIZE];
	UWORD	type;
} nic_eth_hdr_t;

BOOL nic_int_waiting(void);
void nic_online(void);
void nic_offline(void);
int nic_init(void);
int nic_poll(void);
int nic_recv(UBYTE *buf, unsigned int length);
int nic_send(const UBYTE *buf, unsigned int length);
void nic_reset_interrupt(void);
void nic_disable_interrupt(void);

void nic_get_mac_address(UBYTE *buf);
void nic_set_mac_address(UBYTE *addr);

#endif /* NIC_H_ */
