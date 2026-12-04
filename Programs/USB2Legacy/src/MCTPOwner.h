/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef USB2_LEGACY_MCTP_OWNER_H
#define USB2_LEGACY_MCTP_OWNER_H

#include "Legacy.h"
#include "MCTP.h"

#include <dos/dosextens.h>
#include <devices/usb2mctp.h>

#define MCTP_MT4 6000000U
#define MCTP_BASE_FRAME ( MCTP_USB_HEADER + 4 + 64 )
#define MCTP_FORWARD_SLOTS 64

enum MCTPStage
{
	MCTP_STAGE_PREPARE,
	MCTP_STAGE_DISCOVER,
	MCTP_STAGE_READ_ID,
	MCTP_STAGE_READ_UUID,
	MCTP_STAGE_SELECT,
	MCTP_STAGE_ASSIGN,
	MCTP_STAGE_CONFIRM,
	MCTP_STAGE_VERIFY,
	MCTP_STAGE_ALLOCATE,
	MCTP_STAGE_UPDATE,
	MCTP_STAGE_PROBE,
	MCTP_STAGE_ONLINE,
	MCTP_STAGE_RETRY
};

struct MCTPIdentity
{
	struct USB2_PortPath Path;
	U32 Number;
	U16 Vendor;
	U16 Product;
	U8 UUID[MCTP_UUID_SIZE];
};

struct MCTPLease
{
	struct MCTPIdentity Identity;
	USB2_ID Interface;
	USB2_ID Function;
	U64 CheckAt;
	U64 Reclaimed;
	U8 MissingChecks;
	U8 Static;
	U8 Pooled;
};

struct MCTPLink
{
	struct MCTPLink *Next;
	struct USB2_Register *Reg;
	struct USB2_EPResource *In;
	struct USB2_EPResource *Out;
	struct MCTPIdentity Identity;
	struct USB2_Interface USBInterface;
	USB2_ID Interface;
	enum MCTPStage Stage;
	U64 Ready;
	U64 Deadline;
	U64 InstanceExpires[MCTP_INSTANCE_MASK + 1];
	U64 NotifyUntil;
	U32 RxOffset;
	U32 RxSize;
	U32 FrameUsed;
	U32 FrameSize;
	U8 Rx[MCTP_SPAN_BUFFER];
	U8 Frame[MCTP_MAX_FRAME];
	U8 Message[USB2_MCTP_MAX_MESSAGE];
	U64 MessageDeadline;
	U64 TagUntil[MCTP_TAG_MASK + 1];
	U8 TagPeer[MCTP_TAG_MASK + 1];
	U16 MessageUsed;
	U8 MessageSource;
	U8 MessageTag;
	U8 MessageSequence;
	U8 MessageComplete;
	U64 ClientReplyUntil;
	U8 ClientReplyPeer;
	U8 ClientReplyTag;
	U8 Tx[MCTP_USB_PACKET];
	U8 Forward[MCTP_FORWARD_SLOTS][MCTP_BASE_FRAME];
	U64 ForwardAt[MCTP_FORWARD_SLOTS];
	USB2_ID ForwardFrom[MCTP_FORWARD_SLOTS];
	U8 ForwardRead;
	U8 ForwardCount;
	U8 PreferClient;
	U8 Address;
	U8 Medium;
	U8 PortNumber;
	U8 PortValid;
	U8 PeerBridge;
	U8 PoolFirst;
	U8 PoolCount;
	U8 PoolActive;
	U8 PoolRequest;
	U8 PoolQuery;
	U8 RouteCursor;
	U8 RouteNext;
	U64 RouteAt;
	U64 ProbeAt;
	U64 ReclaimAt;
	U8 Request[MCTP_BASE_FRAME];
	U8 Response[MCTP_USB_HEADER + 4 + 64];
	U8 Reply[1 + MCTP_UUID_SIZE];
	U8 RequestLength;
	U8 ReplyLength;
	U8 Attempt;
	U8 Instance;
	U8 Tag;
	U8 Current;
	U8 Assigned;
	U8 TxKind;
	U8 Reading;
	U8 Notified;
	U8 ResponseLength;
	U8 Spanning;
	U8 Drain;
	U8 RxMore;
	U8 Aggregate;
	U8 Destination;
	U8 LegacyFrame;
	U8 Detached;
	U8 Quarantined;
	U8 Input;
	U8 Output;
	U8 Alternate;
	U8 Previous;
	U8 Restore;
	U8 EIDType;
	U8 StaticEID;
	U8 ProbeMisses;
	U8 Known;
	U8 Static;
	U8 NeedSet;
	U8 Full;
	U8 Faulted;
	U8 Opening;
	U8 Conflict;
	U8 LastNotify[3];
};

struct MCTPOwner
{
	struct MCTPLink *Links;
	struct MsgPort *Port;
	struct MsgPort *RecoveryPort;
	struct MsgPort *ClientPort;
	struct MsgPort *ClientOwner;
	U32 ClientToken;
	U64 ClientLease;
	U64 ClientDeadline;
	struct USB2_MCTP_Message *ClientSend;
	struct MCTPLink *ClientLink;
	U32 ClientOffset;
	U8 ClientSequence;
	struct MCTPLink *Recovering;
	struct DeathMessage RecoveryDeath;
	struct MCTPLease Leases[MCTP_EID_MAX + 1];
	U32 BusController[32];
	U8 BusIsPCI[32];
	U8 BusCount;
	U64 Startup;
	U8 EID;
	U8 First;
	U8 Last;
	U8 CanAssign;
	U8 Passive;
	U8 Bridge;
	U8 Discovered;
	U8 Peer;
};

U8 MCTP_Reserve( struct MCTPOwner *owner, struct MCTPLink *link );
S32 MCTP_Conflict( const struct MCTPOwner *owner, const struct MCTPLink *link );
S32 MCTP_CanSet( const struct MCTPOwner *owner, const struct MCTPLink *link );
void MCTP_ConfirmLease( struct MCTPOwner *owner, const struct MCTPLink *link, U64 now );
void MCTP_ReclaimLink( struct MCTPOwner *owner, struct MCTPLink *link, U64 now );
void MCTP_CheckLeases( struct MCTPOwner *owner, U64 now );
void MCTP_ReleaseLink( struct MCTPOwner *owner, const struct MCTPLink *link, U64 now );
S32 MCTP_PumpLink( struct MCTPOwner *owner, struct MCTPLink *link, U64 now );
S32 MCTP_ReservePool( struct MCTPOwner *owner, struct MCTPLink *link, U8 count );
struct MCTPLink *MCTP_FindRoute( const struct MCTPOwner *owner, U8 eid );
void MCTP_Forward( struct MCTPOwner *owner, const struct MCTPLink *from, const U8 *packet, U32 size, U64 now );
U8 MCTP_BuildRouteUpdate( const struct MCTPOwner *owner, struct MCTPLink *link, U8 *request );
U8 MCTP_RouteReply( const struct MCTPOwner *owner, const struct MCTPLink *link, const U8 *packet, U32 size, U8 *reply );
U8 MCTP_Respond( struct MCTPOwner *owner, const struct MCTPLink *link, const U8 *packet, U32 size, U8 *reply );
S32 Legacy_MCTPEndpoint( struct USB2_Register *reg, const struct LegacyTarget *target );
S32 MCTP_OpenClients( struct MCTPOwner *owner );
void MCTP_CloseClients( struct MCTPOwner *owner );
void MCTP_PollClients( struct MCTPOwner *owner, U64 now );
void MCTP_ClientDone( struct MCTPOwner *owner, S32 result, U64 now );
U8 MCTP_ClientPacket( struct MCTPOwner *owner, U8 *packet );
void MCTP_ReceiveMessage( struct MCTPLink *link, const U8 *packet, U32 size, U64 now );
void MCTP_StopLink( struct MCTPLink *link );

#endif
