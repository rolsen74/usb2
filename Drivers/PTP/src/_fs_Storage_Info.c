
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"

// --

static U64
StorageValue( const U8 *data )
{
	U32 low;
	U32 high;

	memcpy( &low, data, sizeof( low ) );

	memcpy( &high, data + sizeof( low ), sizeof( high ) );

	return ( ( (U64) LE_SWAP32( high ) << 32 ) | LE_SWAP32( low ) );
}

// --

void
_fs_Storage_Info( struct CameraInfoNode *camera, struct FS_ObjNode *store, U32 id,
	struct FS_StorageSpace *space, STR description, STR label )
{
	struct CommandMessage request;

	const U8 *data;
	U64 capacity;
	U64 free_space;
	U32 remaining;
	U32 bytes;
	S32 error;

	space->Capacity = 0;
	space->Free = 0;

	if ( description )
	{
		description[0] = 0;
		label[0] = 0;
	}

	if ( ! camera->cin_CanReadStorageInfo )
	{
		return;
	}

	memset( &request, 0, sizeof( request ) );

	request.cm_Operation = PTP_Get_Storage_Info;
	request.cm_ParameterCount = 1;
	request.cm_Parameters[0] = id;
	request.cm_Allocate = TRUE;
	request.cm_WantData = TRUE;
	// Fixed fields followed by two PTP strings of up to 255 UTF-16 units each.
	request.cm_Limit = PTP_StorageInfo_Strings + 2 * ( 1 + 2 * 255 );

	error = store ? _fs_Camera_Request_Node( store, &request ) : _fs_Camera_Request( camera, &request );

	if ( ( ! error ) && ( request.cm_Data ) && ( request.cm_Actual >= PTP_StorageInfo_Strings ) )
	{
		capacity = StorageValue( request.cm_Data + PTP_StorageInfo_MaxCapacity );

		free_space = StorageValue( request.cm_Data + PTP_StorageInfo_FreeSpace );

		// Both protocols use the 32-bit free-space sentinel. PTP also uses it for capacity.
		if ( ( capacity != UINT64_MAX ) && ( free_space != UINT32_MAX ) && ( free_space <= capacity ) &&
			( ( camera->cin_MTP ) || ( capacity != UINT32_MAX ) ) )
		{
			space->Capacity = capacity;
			space->Free = free_space;
		}

		if ( ( description ) && ( request.cm_Actual > PTP_StorageInfo_Strings ) )
		{
			data = request.cm_Data + PTP_StorageInfo_Strings;
			remaining = request.cm_Actual - PTP_StorageInfo_Strings;

			bytes = _ptp_Read_Name( data, remaining, description, 127 );

			if ( bytes )
			{
				_ptp_Read_Name( data + bytes, remaining - bytes, label, 127 );
			}
		}
	}

	FreeVec( request.cm_Data );
}

// --
