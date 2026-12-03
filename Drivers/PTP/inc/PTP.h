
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

#ifndef INC_PTP_H
#define INC_PTP_H

// --

enum ContainerType
{
	CTYPE_Command = 1,
	CTYPE_Data,
	CTYPE_Response,
	CTYPE_Event,
};

#define PTP_Get_Device_Info		0x1001
#define PTP_Open_Session		0x1002
#define PTP_Close_Session		0x1003
#define PTP_Get_Storage_IDs		0x1004
#define PTP_Get_Storage_Info		0x1005
#define PTP_Get_Object_Handles	0x1007
#define PTP_Get_Object_Info		0x1008
#define PTP_Get_Object			0x1009
#define PTP_Send_Object_Info		0x100c
#define PTP_Send_Object			0x100d
#define PTP_Get_Partial_Object	0x101b
#define PTP_Get_Thumb 0x100a
#define PTP_Delete_Object 0x100b
#define PTP_Initiate_Capture 0x100e
#define PTP_Get_DevicePropDesc 0x1014
#define PTP_Get_DevicePropValue 0x1015
#define PTP_Set_DevicePropValue 0x1016
#define PTP_Move_Object 0x1019
#define PTP_MTP_GetObjectPropsSupported 0x9801
#define PTP_MTP_GetObjectPropDesc 0x9802
#define PTP_MTP_GetPartialObject64 0x95c1
#define PTP_MTP_GetObjectPropValue 0x9803
#define PTP_MTP_SetObjectPropValue 0x9804
#define PTP_MTP_GetObjectPropList 0x9805
#define PTP_MTP_SendObjectPropList 0x9808
#define PTP_MTP_StorageID 0xdc01
#define PTP_MTP_ObjectFormat 0xdc02
#define PTP_MTP_ParentObject 0xdc0b
#define PTP_MTP_ObjectSize 0xdc04
#define PTP_MTP_ObjectFileName 0xdc07
#define PTP_MTP_DateModified 0xdc09
#define PTP_MTP_TypeU64 0x0008
#define PTP_MTP_TypeString 0xffff
#define PTP_Format_Association 0x3001

#define PTP_Response_SessionNotOpen 0x2003
#define PTP_Response_SessionAlreadyOpen 0x201e
#define PTP_Response_TransactionCancelled 0x201f
#define PTP_Response_Unsupported	0x2005
#define PTP_Response_DevicePropUnsupported 0x200a
#define PTP_Response_NoThumbnail 0x2010
#define PTP_Response_MTP_ObjectTooLarge 0xa809
#define PTP_Response_MTP_ObjectPropUnsupported 0xa80a
#define PTP_Response_InvalidHandle	0x2009
#define PTP_Response_Incomplete	0x2007
#define PTP_Response_InvalidStorage	0x2008
#define PTP_Response_InvalidFormat	0x200b
#define PTP_Response_StoreFull		0x200c
#define PTP_Response_WriteProtected	0x200d
#define PTP_Response_StoreReadOnly	0x200e
#define PTP_Response_AccessDenied	0x200f
#define PTP_Response_StoreUnavailable	0x2013
#define PTP_Response_Busy			0x2019
#define PTP_Response_InvalidParent	0x201a
#define PTP_Response_OK			0x2001

#define PTP_Event_ObjectAdded		0x4002
#define PTP_Event_ObjectRemoved		0x4003
#define PTP_Event_ObjectInfoChanged	0x4007
#define PTP_Event_StoreAdded		0x4004
#define PTP_Event_StoreRemoved		0x4005
#define PTP_Event_DeviceInfoChanged 0x4008
#define PTP_Event_DeviceReset 0x400b
#define PTP_Event_StorageInfoChanged 0x400c
#define PTP_Event_UnreportedStatus 0x400e
#define PTP_Event_ObjectPropChanged 0xc801
#define PTP_USB_Cancel 0x64
#define PTP_USB_DeviceReset 0x66
#define PTP_USB_GetDeviceStatus 0x67
#define PTP_USB_Event_MaxSize		24
#define PTP_StorageInfo_Access		4
#define PTP_StorageInfo_MaxCapacity	6
#define PTP_StorageInfo_FreeSpace	14
#define PTP_StorageInfo_Strings		26

#define PTP_STORAGE_ACCESS_READ_WRITE	0x0000
#define PTP_STORAGE_ACCESS_READ_ONLY	0x0001
#define PTP_STORAGE_ACCESS_READ_ONLY_DELETE	0x0002
#define PTP_STORAGE_ACCESS_UNKNOWN	0xffff

#pragma pack(1)

struct PTP_Container
{
	U32		Length;
	U16		Type;
	U16		Code;
	U32		TransID;
	U32		Parms[5];
};

#pragma pack(0)

// --

#endif
