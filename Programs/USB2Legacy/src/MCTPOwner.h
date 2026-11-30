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

#define MCTP_MT4 6000000U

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
};

struct MCTPLink
{
	struct MCTPLink *Next;
	struct USB2_Register *Reg;
	struct USB2_EPResource *In;
	struct USB2_EPResource *Out;
	struct MCTPIdentity Identity;
	USB2_ID Interface;
	USB2_ID Function;
	enum MCTPStage Stage;
	U64 Ready;
	U64 Deadline;
	U64 InstanceExpires[MCTP_INSTANCE_MASK + 1];
	U64 NotifyUntil;
	U8 Rx[MCTP_USB_PACKET];
	U8 Tx[MCTP_REQUEST_MAX];
	U8 Request[MCTP_REQUEST_MAX];
	U8 Notify[MCTP_CONTROL_HEADER + 1];
	U8 Reply[1 + MCTP_UUID_SIZE];
	U8 RequestLength;
	U8 ReplyLength;
	U8 Attempt;
	U8 Instance;
	U8 Tag;
	U8 Current;
	U8 Assigned;
	U8 ConfirmAttempts;
	U8 TxKind;
	U8 Reading;
	U8 Notified;
	U8 NotifyPending;
	U8 Known;
	U8 Static;
	U8 NeedSet;
	U8 Full;
	U8 Faulted;
	U8 Conflict;
	U8 LastNotify[3];
};

struct MCTPOwner
{
	struct MCTPLink *Links;
	struct MsgPort *Port;
	struct MCTPLease Leases[MCTP_EID_MAX + 1];
	U64 Startup;
	U8 EID;
	U8 First;
	U8 Last;
	U8 CanAssign;
};

U8 MCTP_Reserve( struct MCTPOwner *owner, struct MCTPLink *link );
S32 MCTP_Conflict( const struct MCTPOwner *owner, const struct MCTPLink *link );
S32 MCTP_CanSet( const struct MCTPOwner *owner, const struct MCTPLink *link );
void MCTP_ConfirmLease( struct MCTPOwner *owner, const struct MCTPLink *link, U64 now );
void MCTP_CheckLeases( struct MCTPOwner *owner, U64 now );
void MCTP_ReleaseLink( struct MCTPOwner *owner, const struct MCTPLink *link, U64 now );
S32 MCTP_PumpLink( struct MCTPOwner *owner, struct MCTPLink *link, U64 now );
void MCTP_StopLink( struct MCTPLink *link );

#endif
