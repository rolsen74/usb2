
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#ifndef PCI_ETH_RTL8139_H
#define PCI_ETH_RTL8139_H

#include "PCIEthernet.h"

// --

#define RTL_IDR					 0x00
#define RTL_MAR					 0x08
#define RTL_TSD					 0x10
#define RTL_TSAD				 0x20
#define RTL_RBSTART				 0x30
#define RTL_COMMAND				 0x37
#define RTL_CAPR				 0x38
#define RTL_IMR					 0x3c
#define RTL_ISR					 0x3e
#define RTL_TCR					 0x40
#define RTL_RCR					 0x44
#define RTL_CFG9346				 0x50
#define RTL_CONFIG1				 0x52
#define RTL_MEDIASTATUS			 0x58

#define RTL_RX_EMPTY			 0x01
#define RTL_TX_ENABLE			 0x04
#define RTL_RX_ENABLE			 0x08
#define RTL_RESET				 0x10
#define RTL_LINK_DOWN			 0x04
#define RTL_CONFIG_UNLOCK		 0xc0
#define RTL_ACCEPT_PHYSICAL		 0x02
#define RTL_ACCEPT_MULTICAST	 0x04
#define RTL_ACCEPT_BROADCAST	 0x08
#define RTL_RX_32K				 ( 1U << 12 )
#define RTL_RX_DMA				 ( 7U << 8 )
#define RTL_RX_FIFO				 ( 7U << 13 )
#define RTL_TX_DMA				 ( 6U << 8 )
#define RTL_RX_OK				 0x01
#define RTL_RX_ERRORS			 0x3e
#define RTL_RX_OVERFLOW			 0x50
#define RTL_TX_HOST				 0x2000U
#define RTL_TX_OK				 0x8000U
#define RTL_TX_ERRORS			 0xe0004000U
#define RTL_TX_THRESHOLD		 ( 8U << 16 )

#define RTL_RX_BYTES			 32768U
#define RTL_TX_SLOTS			 4U
#define RTL_TX_BYTES			 2048U
#define RTL_DMA_BYTES			 ( RTL_RX_BYTES + RTL_TX_SLOTS * RTL_TX_BYTES )
#define RTL_CRC_BYTES			 4U
#define RTL_RX_HEADER_BYTES		 4U
#define RTL_CAPR_OFFSET			 16U
#define RTL_RX_INCOMPLETE_LENGTH 0xfff0U

// --

static inline U16
ReadWord ( struct PCIEthBase * base, U32 offset )
{
	return ( LE_SWAP16 ( *(volatile U16 *)( base->Registers + offset ) ) );
}

// --

static inline U32
ReadLong ( struct PCIEthBase * base, U32 offset )
{
	return ( LE_SWAP32 ( *(volatile U32 *)( base->Registers + offset ) ) );
}

// --

static inline void
WriteWord ( struct PCIEthBase * base, U32 offset, U16 value )
{
	*(volatile U16 *)( base->Registers + offset ) = LE_SWAP16 ( value );
}

// --

static inline void
WriteLong ( struct PCIEthBase * base, U32 offset, U32 value )
{
	*(volatile U32 *)( base->Registers + offset ) = LE_SWAP32 ( value );
}

// --

BOOL RTL8139_Reset ( struct PCIEthBase * base, struct DOSIFace * dos );

#endif
