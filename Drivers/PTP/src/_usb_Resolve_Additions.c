
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"

// --

void
_usb_Resolve_Additions( struct USB_Struct *us )
{
	struct CameraInfoNode *camera;
	struct PTPObjectAddition *addition;
	struct CommandMessage request;

	U32 budget;
	U32 handle;
	U32 storage;
	U32 parent;
	U32 generation;

	if ( ! us->us_AdditionCount )
	{
		return;
	}

	camera = &us->us_CameraNode;
	budget = us->us_AdditionCount;

	while( ( budget-- ) && ( us->us_AdditionCount ) && ( ! us->us_Detached ) && ( ! us->us_TransportFailed ) )
	{
		handle = us->us_AdditionHandles[0];
		us->us_AdditionCount--;
		generation = camera->cin_StorageGeneration;

		memmove( us->us_AdditionHandles, us->us_AdditionHandles + 1, us->us_AdditionCount * sizeof( handle ) );

		memset( &request, 0, sizeof( request ) );

		request.cm_Operation = PTP_Get_Object_Info;
		request.cm_ParameterCount = 1;
		request.cm_Parameters[0] = handle;
		request.cm_WantData = TRUE;
		request.cm_Allocate = TRUE;
		request.cm_Limit = PTP_METADATA_LIMIT;
		request.cm_Fenced = TRUE;
		request.cm_Generation = generation;

		_usb_Transaction( us, &request );

		if ( ( ! us->us_Detached ) && ( generation == camera->cin_StorageGeneration ) &&
			( request.cm_Response != PTP_Response_InvalidHandle ) )
		{
			ObtainSemaphore( &camera->cin_Gate );

			if ( ( ! request.cm_Error ) && ( request.cm_Actual >= 52 ) )
			{
				memcpy( &storage, request.cm_Data, sizeof( storage ) );

				memcpy( &parent, request.cm_Data + 38, sizeof( parent ) );

				parent = LE_SWAP32( parent );

				if ( camera->cin_AdditionCount == PTP_MAX_ADDITIONS )
				{
					camera->cin_RescanSerial = ++camera->cin_AdditionSerial;
					camera->cin_AdditionCount = 0;
				}

				addition = &camera->cin_Additions[camera->cin_AdditionCount++];
				addition->Serial = ++camera->cin_AdditionSerial;
				addition->Handle = handle;
				addition->Storage = LE_SWAP32( storage );
				addition->Parent = parent == 0xffffffffU ? 0 : parent;
			}
			else
			{
				camera->cin_RescanSerial = ++camera->cin_AdditionSerial;
				camera->cin_AdditionCount = 0;
			}

			ReleaseSemaphore( &camera->cin_Gate );
		}

		FreeVec( request.cm_Data );
	}

	ObtainSemaphore( &camera->cin_Gate );

	camera->cin_AdditionsPending = us->us_AdditionCount != 0;

	ReleaseSemaphore( &camera->cin_Gate );
}

// --
