
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#ifndef PCI_ETHERNET_H
#define PCI_ETHERNET_H

#include <devices/timer.h>
#include <dos/dos.h>
#include <expansion/pci.h>
#include <interfaces/dos.h>
#include <interfaces/exec.h>
#include <interfaces/expansion.h>
#include <interfaces/timer.h>
#include <interfaces/usb2eth.h>
#include <interfaces/utility.h>
#include <stddef.h>
#include <stdint.h>

#include "Driver.h"
#include "Sana2Commands.h"

// --

typedef uint8 U8;
typedef uint16 U16;
typedef uint32 U32;
typedef int8 S8;
typedef int32 S32;
typedef APTR PTR;

#define SEC_CODE
#define LE_SWAP16( value ) __builtin_bswap16( value )
#define LE_SWAP32( value ) __builtin_bswap32( value )

#define ETH_ADDR_BYTES 6U
#define ETH_HEADER_BYTES 14U
#define ETH_PAYLOAD_BYTES 1500U
#define ETH_FRAME_BYTES ( ETH_HEADER_BYTES + ETH_PAYLOAD_BYTES )
#define ETH_MIN_FRAME 60U
#define ETH_DMA_ALIGN 4096U

#define ETH_RX_EMPTY 0
#define ETH_RX_BAD (-1)
#define ETH_RX_FAULT (-2)
#define ETH_TX_BUSY 0
#define ETH_TX_DONE 1
#define ETH_TX_FAILED (-1)

struct PCIEthOpener
{
	PTR CopyTo;
	PTR CopyFrom;
	struct Hook *Filter;
	struct Hook *CopyHook;
	U32 Refs;
	BOOL Closing;
	BOOL PacketStarted;
};

struct PCIEthSubmission
{
	struct Node Node;
	struct IOSana2Req *Request;
	struct PCIEthOpener *Opener;
	BOOL Cancelled;
};

struct PCIEthBase
{
	struct Library Library;
	struct PCIIFace *PCI;
	struct PCIDevice *Device;
	struct TimerIFace *Timer;
	struct Task *Worker;
	struct MsgPort *Inbox;
	struct SignalSemaphore Lock;
	struct List Submissions;

	// Only the worker touches these queues and the running controller.
	struct List Reads;
	struct List Writes;
	struct List Events;
	struct List Multicast;
	struct List Types;
	struct IOSana2Req *Transmit;
	U32 TxLength;
	U32 TxType;
	struct TimeVal TxStarted;
	struct Sana2DeviceStats Stats;
	BOOL Online;
	BOOL Configured;
	BOOL Fault;
	BOOL Link;

	U32 Opens;
	BOOL Exclusive;

	U8 *DMA;
	volatile U8 *Registers;
	U32 DMAAddress;
	// Intel uses a descriptor number and RTL8139 uses a byte offset.
	U32 RxIndex;
	U32 TxIndex;
	U16 OriginalCommand;
	BOOL CommandChanged;

	U8 FactoryAddress[ETH_ADDR_BYTES];
	U8 Address[ETH_ADDR_BYTES];
	U8 ReceiveFrame[ETH_FRAME_BYTES];
	U8 TransmitFrame[ETH_FRAME_BYTES];
};

extern struct ExecIFace *IExec;
extern struct UtilityIFace *IUtility;
extern const struct USB2EthOps PCIEth_Ops;

BOOL PCIEth_Claim( struct PCIEthBase *base );
void PCIEth_Release( struct PCIEthBase *base );
BOOL PCIEth_MapBAR( struct PCIEthBase *base, U32 bar, U32 bytes );
BOOL PCIEth_AllocateDMA( struct PCIEthBase *base, U32 bytes );
BOOL PCIEth_EnableDMA( struct PCIEthBase *base );
BOOL PCIEth_DisableDMA( struct PCIEthBase *base );

static inline void
PCIEth_Barrier( void )
{
	__asm__ volatile ( "sync" : : : "memory" );
}

// --

BOOL Controller_Probe( struct PCIEthBase *base, struct DOSIFace *dos );
BOOL Controller_Start( struct PCIEthBase *base );
void Controller_Stop( struct PCIEthBase *base );
BOOL Controller_Link( struct PCIEthBase *base );
// A positive length or ETH_RX_BAD retires a record. ETH_RX_EMPTY leaves the ring unchanged.
// ETH_RX_FAULT leaves an invalid record in place for offline recovery.
S32 Controller_Receive( struct PCIEthBase *base );
void Controller_Send( struct PCIEthBase *base, U32 length );
// Retire a completed transmit slot. ETH_TX_BUSY keeps controller ownership.
S32 Controller_PollTransmit( struct PCIEthBase *base );

BOOL PCIEth_StartWorker( struct PCIEthBase *base, struct DOSIFace *dos );
BOOL PCIEth_Cancelled( struct PCIEthBase *base, struct IOSana2Req *request );
void PCIEth_Reply( PTR context, struct IOSana2Req *request );
void PCIEth_Signal( struct PCIEthBase *base, U32 events );
void PCIEth_Dispatch( struct PCIEthBase *base, struct IOSana2Req *request );
void PCIEth_Offline( struct PCIEthBase *base );
void PCIEth_Flush( struct PCIEthBase *base, S8 error, U32 wire );
void PCIEth_Poll( struct PCIEthBase *base );
BOOL PCIEth_ValidAddress( const U8 *address );

#endif
