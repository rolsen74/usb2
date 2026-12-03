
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
#define PTP_MAX_FORMATS 128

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

enum PTPCapability
{
	PTP_CAP_GET_PROP = 1U << 0,
	PTP_CAP_GET_PROP_LIST = 1U << 1,
	PTP_CAP_SET_PROP = 1U << 2,
	PTP_CAP_SEND_PROP_LIST = 1U << 3,
	PTP_CAP_SEND_INFO = 1U << 4,
	PTP_CAP_DELETE = 1U << 5,
	PTP_CAP_MOVE = 1U << 6,
	PTP_CAP_CAPTURE = 1U << 7,
	PTP_CAP_THUMBNAIL = 1U << 8,
	PTP_CAP_DESCRIBE_DEVICE_PROP = 1U << 9,
	PTP_CAP_GET_DEVICE_PROP = 1U << 10,
	PTP_CAP_SET_DEVICE_PROP = 1U << 11,
	PTP_CAP_PARTIAL = 1U << 12,
	PTP_CAP_PARTIAL64 = 1U << 13,
	PTP_CAP_ANDROID_LARGE_UPLOAD = 1U << 14,
	PTP_CAP_OBJECT_CHANGE = 1U << 15,
	PTP_CAP_GET_PROPS_SUPPORTED = 1U << 16,
	PTP_CAP_GET_PROP_DESC = 1U << 17,
	PTP_CAP_ANDROID = 1U << 18,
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
	S32 cin_StorageEvents;
	S32 cin_ObjectEvents;
	S32 cin_NoDirectoryBatch;
	U32 cin_StorageInfoSerial;
	S32						cin_Apple;
	S32						cin_MTP;
	S32						cin_Online;
	S32						cin_CanUpload;
	U32 cin_Capabilities;
	U32 cin_FormatCount;
	U16 cin_Formats[PTP_MAX_FORMATS];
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
	S32 cm_Cancelled;
	const volatile ULONG *cm_ExternalCancel;
	U32 cm_Requires;
	U16						cm_Operation;
	U16						cm_Response;
	U32						cm_ParameterCount;
	U32						cm_Parameters[5];
	U8 *					cm_Data;
	U64						cm_Limit;
	U64						cm_Actual;
	U32						cm_Reply[5];
	U32						cm_ReplyCount;
	BPTR					cm_Output;
	BPTR					cm_Input;
	S32						cm_SendData;
	S32 cm_NoObjectData;
	S32						cm_Allocate;
	S32						cm_WantData;
	S32					cm_Error;
};

// --

#endif
