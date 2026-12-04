
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef WIRED_UNIT_H
#define WIRED_UNIT_H

/**************************************************************************/

#ifndef WIRED_MAX_TX_FRAMES
#define WIRED_MAX_TX_FRAMES 1U
#endif

struct TxFrame
{
	struct IOSana2Req *Request;
	U16 Length;
	U16 Type;
};

struct IONode
{
	struct Node 		Node;
	uint8 *			    Buffer;
	U32			    BufferSize;
	int				Active;
	int				AbortError;
	U32 AbortWire;
	U32 TxCount;
	struct TxFrame TxFrames[WIRED_MAX_TX_FRAMES];

	struct USB2_IORequest *   USBRequest;
};

struct devUnit
{
	struct Unit				unit_Base;
	ULONG					unit_UnitNumber;

	int					unit_Running;
	U8 unit_AcceptIO;
	U8 unit_Exclusive;
#ifdef WIRED_ENABLE_PROMISCUOUS
	U8 unit_Promiscuous;
	struct IOSana2Req *unit_PromiscuousRequest;
#endif
	struct List unit_Requests;
	struct SignalSemaphore unit_DispatchLock;

	WIRED_CHIP_FIELDS

	int					unit_Online;
	int					unit_Configured;
	int					unit_Support_GMII;

	struct List				unit_RxList;

	struct List				unit_TxList;
	
	struct List				unit_EventsList;

	struct List				unit_SampleList;
	struct List				unit_MultiCastList;
	struct List unit_MulticastRanges;
	struct List unit_TrackedTypes;
	U32					unit_MultiCastRejects;

	struct MsgPort *		unit_BeginIOMsgPort;
	U32					unit_BeginIOMsgPortBit;


	struct USB2IFace *unit_IUSB2;
	struct USB2_Interface *unit_USBInterface;
	struct USB2_Register *unit_USBRegister;
	struct USB2_IORequest *unit_USBControlIOReq;
	S32 unit_USBControlError;
	struct MsgPort *unit_LinkPort;
	struct TimeRequest *unit_LinkTimer;
	U8 unit_LinkTimerPending;
	U8 unit_LinkUp;
	U8 unit_RxHalted;
	U8 unit_TxHalted;
	U8 unit_RxRecovery;
	U8 unit_TxRecovery;
	U8 unit_ControlNeedsSetup;
	struct USB2_EPResource *unit_USBBulkIn;
	struct USB2_EPResource *unit_USBBulkOut;
	struct List unit_USBBulkInActiveList;
	struct List unit_USBBulkInFreeList;
	struct List unit_USBBulkOutActiveList;
	struct List unit_USBBulkOutFreeList;

	uint8					unit_DefaultAddress[6];			// default MAC (hardware) address
	uint8					unit_CurrentAddress[6];			// current MAC address

	uint64					unit_Reconfigurations;			// Statistics
	uint64					unit_Overruns;

	uint64					unit_BadData;
	uint64					unit_UnknownTypesReceived;
	uint64					unit_PacketsReceived;
	uint64					unit_PacketsSent;
	struct TimeVal			unit_LastStart;
};

/**************************************************************************/

void UpdateThroughput( struct devUnit *unit, U32 sent, U32 received );
S32 Wired_OpenLinkTimer( struct devUnit *unit );
void Wired_CloseLinkTimer( struct devUnit *unit );
void Wired_ArmLinkTimer( struct devUnit *unit );
void Wired_UpdateLink( struct devUnit *unit );

S32 Wired_ControlRequest( struct devUnit *unit, U8 type, U8 request, U16 value, U16 index, U8 *data, U16 length );
S32 Wired_ControlTimed( struct devUnit *unit, U8 type, U8 request, U16 value, U16 index,
	U8 *data, U16 length, U32 *actual, U32 timeout );
S32 Wired_ControlRead( struct devUnit *unit, U8 request, U16 value, U16 index, U8 *data, U16 length, U32 *actual );
S32 Wired_SetMacAddress( struct devUnit *unit, const U8 *address );
void Wired_SetMulticast( struct devUnit *unit, struct IOSana2Req *ioreq, S32 range );

struct WiredPacketStats
{
	U64 Received;
	U64 Sent;
	U64 Bad;
	U64 Overruns;
};

void Wired_GetPacketStats( struct devUnit *unit, struct WiredPacketStats *stats );
#define WIRED_DEFAULT_BPS(unit) ( ( unit )->unit_Support_GMII ? 1000000000U : 100000000U )

#ifndef WIRED_LINK_BPS
#define WIRED_LINK_BPS(unit) WIRED_DEFAULT_BPS( unit )
#endif

S32 Wired_PHYLink( struct devUnit *unit );
S32 Wired_DecodeRX( struct devUnit *unit, U8 *buffer, U32 size );
U32 Wired_FrameTX( struct devUnit *unit, U8 *buffer, U32 length );

// --

int Driver_Setup( struct devUnit *unit );

int unit_Process_Init( struct devUnit *unit, struct USB2_DriverMessage *msg );
void unit_Process_Free( struct devUnit *unit );
int unit_Process_InitMisc( struct devUnit *unit );
void unit_Process_FreeMisc( struct devUnit *unit );
int unit_Process_InitUSB( struct devUnit *unit, struct USB2_DriverMessage *msg );
void unit_Process_FreeUSB( struct devUnit *unit );
void unit_Process_MainLoop( struct devUnit *unit );
void Handle_BeginIOMessages( struct devUnit *unit );
void Handle_AbortIOMessages( struct devUnit *unit );
struct SanaRequest *FindSanaRequest( struct devUnit *unit, const struct IOSana2Req *request );
void ReplySanaRequest( APTR adapter, struct IOSana2Req *request );
void SignalSanaEvent( struct devUnit *unit, U32 events );
void Handle_USBFunction( struct devUnit *unit );
void Handle_BulkInMessages( struct devUnit *unit );
void Handle_BulkOutMessages( struct devUnit *unit );
struct IONode *AllocIONode( struct USB2_EPResource *resource, U32 index );
void FreeIONode( struct devUnit *unit, struct IONode *node );
void AbortPacketIO( struct devUnit *unit, U32 wire );
void Schedule_RxIOReq( struct devUnit *unit );
void Schedule_TxIOReq( struct devUnit *unit );
S32 AbortReqOnList( struct devUnit *unit, struct List *list, struct IOSana2Req *abort_ioreq, U32 wire_error );
void ReadPacket( struct devUnit *unit, U8 *data, U32 length );
int Copy_To_Buffer( struct devUnit *unit, struct IOSana2Req *ioreq, APTR buffer );
U32 TXFrameSize( const struct IOSana2Req *request );
S32 PrepareTXFrame( struct devUnit *unit, struct IOSana2Req *request, U8 *frame, U32 capacity, struct TxFrame *entry );
void SubmitTX( struct devUnit *unit, struct IONode *node, U32 length );
int SendPacket( struct devUnit *unit, struct IONode *node, struct IOSana2Req *request );
int Copy_From_Buffer( struct devUnit *unit, struct IOSana2Req *ioreq, APTR buffer );

#endif

