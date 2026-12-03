
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"
#include <devices/usb2ptp.h>

// --

S32
_fs_Camera_Command( struct FS_Struct *fs, struct USB2_PTPCameraRequest *command, U32 size )
{
	struct CommandMessage request;
	struct FS_ObjNode *node;
	struct CameraInfoNode *camera;

	U32 required;
	S32 error;

	if ( ( ! command ) || ( size != sizeof( *command ) ) )
	{
		return ( ERROR_REQUIRED_ARG_MISSING );
	}

	command->Actual = 0;

	if ( ( ! command->Path ) || ( ! command->Path[0] ) || ( command->Length > PTP_METADATA_LIMIT ) ||
		( ( command->Operation != USB2_PTP_CAPTURE ) && ( ( ! command->Data ) || ( ! command->Length ) ) ) ||
		( command->Code > 0xffffU ) )
	{
		return ( ERROR_BAD_NUMBER );
	}

	ObtainSemaphore( &fs->fs_Semaphore );

	node = _fs_Node_Locate_Rel( fs, &error, NULL, (STR) command->Path );

	if ( ! node )
	{
		goto done;
	}

	camera = node->on_CameraRoot ? node->on_CameraRoot->on_Camera : NULL;

	if ( ! camera )
	{
		error = ERROR_OBJECT_WRONG_TYPE;
		goto done;
	}

	memset( &request, 0, sizeof( request ) );

	required = 0;
	request.cm_WantData = TRUE;
	request.cm_ExternalCancel = &command->Cancelled;
	request.cm_Data = command->Data;
	request.cm_Limit = command->Length;
	request.cm_ParameterCount = 1;
	request.cm_Parameters[0] = command->Code;

	switch ( command->Operation )
	{
		case USB2_PTP_CAPTURE:
			if ( ( node != node->on_CameraRoot ) && ( node != node->on_StorageRoot ) )
			{
				error = ERROR_OBJECT_WRONG_TYPE;
				goto done;
			}

			required = PTP_CAP_CAPTURE;
			request.cm_Operation = PTP_Initiate_Capture;
			request.cm_ParameterCount = 2;
			request.cm_Parameters[0] = node->on_Storage;
			request.cm_Parameters[1] = command->Code;
			request.cm_WantData = FALSE;
			break;

		case USB2_PTP_THUMBNAIL:
			if ( ( ! node->on_Handle ) || ( node->on_Type != FSO_TYPE_FILE ) )
			{
				error = ERROR_OBJECT_WRONG_TYPE;
				goto done;
			}

			required = PTP_CAP_THUMBNAIL;
			request.cm_Operation = PTP_Get_Thumb;
			request.cm_Parameters[0] = node->on_Handle;
			break;

		case USB2_PTP_DESCRIBE_PROPERTY:
			required = PTP_CAP_DESCRIBE_DEVICE_PROP;
			request.cm_Operation = PTP_Get_DevicePropDesc;
			break;

		case USB2_PTP_GET_PROPERTY:
			required = PTP_CAP_GET_DEVICE_PROP;
			request.cm_Operation = PTP_Get_DevicePropValue;
			break;

		case USB2_PTP_SET_PROPERTY:
			required = PTP_CAP_SET_DEVICE_PROP;
			request.cm_Operation = PTP_Set_DevicePropValue;
			request.cm_WantData = FALSE;
			request.cm_SendData = TRUE;
			break;

		default:
			error = ERROR_ACTION_NOT_KNOWN;
			goto done;
	}

	request.cm_Requires = required;

	error = _fs_Camera_Request_Node( node, &request );

	if ( ! error )
	{
		command->Actual = request.cm_Actual;
	}

done:

	ReleaseSemaphore( &fs->fs_Semaphore );

	return ( error );
}

// --
