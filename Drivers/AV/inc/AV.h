
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef USB2_AV_H
#define USB2_AV_H

#include <proto/exec.h>
#include <interfaces/usb2.h>
#include <interfaces/usb2av.h>

#define AV_HEADER_SIZE 16U
#define AV_ALIGNMENT 32U
#define AV_BUFFER_SIZE 8192U
#define AV_TIMEOUT 2000000U

struct AVDriver
{
	struct Library Library;
	struct SignalSemaphore Lock;
	struct List Functions;
};

struct AVFunction
{
	struct Node Node;
	struct USB2_AVInfo Info;
	struct USB2IFace *USB;
	struct USB2_Interface *Interface;
	struct USB2_Register *Registration;
	struct MsgPort *Commands;
	struct USB2_EPResource *In;
	struct USB2_EPResource *Out;
	U32 ReceiveOffset;
	U32 ReceiveSize;
	S32 Active;
	S32 Stopped;
};

struct AVRequest
{
	struct Message Message;
	struct USB2_AVCommand Command;
	const U8 *Input;
	U8 *Output;
	U32 Size;
	U32 Capacity;
	U32 Actual;
	U32 StreamInterface;
	U32 Alternate;
	U32 Packets;
	S32 Result;
};

U32 AV_Entry( struct USB2DriverIFace *Self, struct USB2_DriverMessage *msg );
U32 AV_GetFunctions( struct USB2AVIFace *Self, struct USB2_AVInfo *entries, U32 capacity );
S32 AV_Control( struct USB2AVIFace *Self, const struct USB2_AVInfo *target,
	const struct USB2_AVCommand *command, const U8 *input, U32 size, U8 *output, U32 capacity, U32 *actual );
S32 AV_Capture( struct USB2AVIFace *Self, const struct USB2_AVInfo *target,
	U32 interface, U32 alternate, U32 packets, U8 *output, U32 capacity, U32 *actual );
S32 AV_Submit( struct USB2AVIFace *Self, const struct USB2_AVInfo *target, struct AVRequest *request );
S32 AV_Open( struct AVFunction *av );
void AV_Close( struct AVFunction *av );
S32 AV_CheckStop( struct AVFunction *av );
S32 AV_Exchange( struct AVFunction *av, struct AVRequest *request );
S32 AV_ReadStream( struct AVFunction *av, struct AVRequest *request );

#endif
