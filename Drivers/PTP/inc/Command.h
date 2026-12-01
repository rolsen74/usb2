
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#ifndef INC_ALL_H
#error Include "inc/All.h" first
#endif

#ifndef INC_COMMAND_H
#define INC_COMMAND_H

// --

#define PTP_MAX_REMOVALS 16
#define PTP_MAX_OBJECT_NOTICES 32
#define PTP_CACHED_BUCKETS 64

enum PTPObjectNoticeKind
{
	PTP_NOTICE_ADDED,
	PTP_NOTICE_REMOVED,
	PTP_NOTICE_CHANGED
};

struct PTPObjectNotice
{
	U64 Serial;
	U32 Handle;
	U32 Storage;
	U32 Parent;
	U16 Format;
	enum PTPObjectNoticeKind Kind;
};

struct CameraInfoNode
{
	struct MsgPort *		cin_MsgPort;
	struct SignalSemaphore	cin_Gate;
	struct FS_ObjNode *		cin_DirNode;
	struct FS_ObjNode *cin_CachedObjects[PTP_CACHED_BUCKETS];
	struct PTPObjectNotice cin_ResolvingNotice;
	struct PTPObjectNotice cin_ObjectNotices[PTP_MAX_OBJECT_NOTICES];
	struct PTPObjectNotice cin_PendingNotices[PTP_MAX_OBJECT_NOTICES];
	struct PTPObjectNotice cin_LostRemovals[PTP_MAX_OBJECT_NOTICES];
	USB2_ID					cin_ID;
	U32						cin_StorageGeneration;
	U32						cin_Removals[PTP_MAX_REMOVALS];
	U32						cin_RemovalCount;
	U64						cin_NoticeSerial;
	U64						cin_ResolvedSerial;
	U64						cin_RescanSerial;
	U64						cin_LostRemovalSerial;
	U32						cin_ObjectNoticeCount;
	U32						cin_PendingNoticeCount;
	U32						cin_LostRemovalCount;
	S32						cin_InvalidateStores;
	S32						cin_EventsReliable;
	S32						cin_Apple;
	S32						cin_MTP;
	S32						cin_Online;
	S32						cin_NoPartial;
	S32						cin_CanUpload;
	S32						cin_CanReadStorageInfo;
	char					cin_Name[127];	// File-system-safe model name
};

enum
{
	CMD_Camera_Added,
	CMD_Camera_Removed,
	CMD_Camera_Transaction,
	CMD_Camera_Fence,
};

struct CommandMessage
{
	struct Message			cm_Message;
	struct CameraInfoNode *	cm_InfoNode;
	struct FS_ObjNode *		cm_Object;
	U64						cm_ObjectSerial;
	U32						cm_Command;
	U32						cm_Generation;
	S32						cm_Fenced;
	U16						cm_Operation;
	U16						cm_Response;
	U32						cm_ParameterCount;
	U32						cm_Parameters[3];
	U8 *					cm_Data;
	U32						cm_Limit;
	U32						cm_Actual;
	U32						cm_Reply[3];
	U32						cm_ReplyCount;
	BPTR					cm_Output;
	BPTR					cm_Input;
	S32						cm_SendData;
	S32						cm_Allocate;
	S32						cm_WantData;
	S32					cm_Error;
};

// --

#endif
