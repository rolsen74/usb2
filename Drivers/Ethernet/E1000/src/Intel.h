
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#ifndef PCI_ETH_INTEL_H
#define PCI_ETH_INTEL_H

#include "PCIEthernet.h"

// --

#define INTEL_CTRL 0x0000
#define INTEL_STATUS 0x0008
#define INTEL_ICR 0x00c0
#define INTEL_IMC 0x00d8
#define INTEL_RCTL 0x0100
#define INTEL_TCTL 0x0400
#define INTEL_TIPG 0x0410
#define INTEL_RDBAL 0x2800
#define INTEL_RDBAH 0x2804
#define INTEL_RDLEN 0x2808
#define INTEL_RDH 0x2810
#define INTEL_RDT 0x2818
#define INTEL_RXDCTL 0x2828
#define INTEL_TDBAL 0x3800
#define INTEL_TDBAH 0x3804
#define INTEL_TDLEN 0x3808
#define INTEL_TDH 0x3810
#define INTEL_TDT 0x3818
#define INTEL_TXDCTL 0x3828
#define INTEL_RAL 0x5400
#define INTEL_RAH 0x5404

#define INTEL_CTRL_RESET ( 1U << 26 )
#define INTEL_CTRL_SLU ( 1U << 6 )
#define INTEL_STATUS_LINK ( 1U << 1 )
#define INTEL_ICR_RXO ( 1U << 6 )
#define INTEL_RCTL_ENABLE ( 1U << 1 )
#define INTEL_RCTL_MULTICAST ( 1U << 4 )
#define INTEL_RCTL_BROADCAST ( 1U << 15 )
#define INTEL_RCTL_STRIP_CRC ( 1U << 26 )
#define INTEL_TCTL_ENABLE ( 1U << 1 )
#define INTEL_TCTL_PAD ( 1U << 3 )
#define INTEL_TIPG_IPGT 10U
#define INTEL_TIPG_IPGR1 ( 8U << 10 )
#define INTEL_TIPG_IPGR2 ( 6U << 20 )
#define INTEL_TCTL_COLLISION ( ( 15U << 4 ) | ( 64U << 12 ) )
#define INTEL_TX_QUEUE_ENABLE ( 1U << 25 )
#define INTEL_RX_QUEUE_ENABLE ( 1U << 25 )
#define INTEL_RAH_VALID ( 1U << 31 )

#define INTEL_RX_DONE 0x01
#define INTEL_RX_EOP 0x02
#define INTEL_RX_FRAME_ERRORS 0x97
#define INTEL_TX_DONE 0x01
#define INTEL_TX_ERRORS 0x0e
#define INTEL_TX_EOP 0x01
#define INTEL_TX_IFCS 0x02
#define INTEL_TX_REPORT 0x08

#define INTEL_RX_COUNT 32U
#define INTEL_TX_COUNT 8U
#define INTEL_BUFFER_BYTES 2048U
#define INTEL_RX_BUFFERS ETH_DMA_ALIGN
#define INTEL_TX_BUFFER ( INTEL_RX_BUFFERS + INTEL_RX_COUNT * INTEL_BUFFER_BYTES )
#define INTEL_DMA_BYTES ( INTEL_TX_BUFFER + ETH_DMA_ALIGN )

struct IntelRX
{
	U32 AddressLow;
	U32 AddressHigh;
	U16 Length;
	U16 Checksum;
	U8 Status;
	U8 Errors;
	U16 Special;
};

struct IntelTX
{
	U32 AddressLow;
	U32 AddressHigh;
	U16 Length;
	U8 ChecksumOffset;
	U8 Command;
	U8 Status;
	U8 ChecksumStart;
	U16 Special;
};

struct IntelRings
{
	struct IntelRX RX[INTEL_RX_COUNT];
	struct IntelTX TX[INTEL_TX_COUNT];
};

_Static_assert( sizeof( struct IntelRX ) == 16, "Intel receive descriptor size" );
_Static_assert( sizeof( struct IntelTX ) == 16, "Intel transmit descriptor size" );
_Static_assert( sizeof( struct IntelRings ) <= ETH_DMA_ALIGN, "Intel rings fit in one page" );

// --

static inline U32
Read( struct PCIEthBase *base, U32 offset )
{
	return ( LE_SWAP32( *(volatile U32 *) ( base->Registers + offset ) ) );
}

// --

static inline void
Write( struct PCIEthBase *base, U32 offset, U32 value )
{
	*(volatile U32 *) ( base->Registers + offset ) = LE_SWAP32( value );
}

// --
#endif
