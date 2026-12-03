
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"

// --

S32
_ptp_Object_Size( struct FS_ObjNode *parent, U32 handle, U64 *size )
{
	struct CommandMessage request;
	struct CameraInfoNode *camera;

	U8 data[20];
	U32 capabilities;
	U32 offset;
	U32 index;
	U64 value;
	S32 error;

	camera = parent->on_CameraRoot->on_Camera;
	capabilities = __atomic_load_n( &camera->cin_Capabilities, __ATOMIC_RELAXED );

	if ( ( ! __atomic_load_n( &camera->cin_MTP, __ATOMIC_RELAXED ) ) || ( ! ( capabilities & ( PTP_CAP_GET_PROP | PTP_CAP_GET_PROP_LIST ) ) ) )
	{
		return ( ERROR_ACTION_NOT_KNOWN );
	}

	memset( &request, 0, sizeof( request ) );

	request.cm_Parameters[0] = handle;
	request.cm_WantData = TRUE;
	request.cm_Data = data;

	if ( capabilities & PTP_CAP_GET_PROP )
	{
		request.cm_Operation = PTP_MTP_GetObjectPropValue;
		request.cm_ParameterCount = 2;
		request.cm_Parameters[1] = PTP_MTP_ObjectSize;
		request.cm_Limit = 8;
		offset = 0;
	}
	else
	{
		request.cm_Operation = PTP_MTP_GetObjectPropList;
		request.cm_ParameterCount = 5;
		request.cm_Parameters[2] = PTP_MTP_ObjectSize;
		request.cm_Limit = sizeof( data );
		offset = 12;
	}

	error = _fs_Camera_Request_Node( parent, &request );

	if ( error )
	{
		return ( error );
	}

	if ( ( offset ) && ( request.cm_Actual == 4 ) && ( ! ( data[0] | data[1] | data[2] | data[3] ) ) )
	{
		return ( ERROR_ACTION_NOT_KNOWN );
	}

	if ( ( request.cm_Actual != offset + 8 ) || ( ( offset ) &&
		( ( data[0] != 1 ) || ( data[1] | data[2] | data[3] ) ||
		  ( data[4] != (U8) handle ) || ( data[5] != (U8) ( handle >> 8 ) ) ||
		  ( data[6] != (U8) ( handle >> 16 ) ) || ( data[7] != (U8) ( handle >> 24 ) ) ||
		  ( data[8] != 4 ) || ( data[9] != 0xdc ) || ( data[10] != PTP_MTP_TypeU64 ) || ( data[11] ) ) ) )
	{
		return ( ERROR_OBJECT_WRONG_TYPE );
	}

	value = 0;

	for ( index = 0; index < 8; index++ )
	{
		value |= (U64) data[offset + index] << ( 8 * index );
	}

	if ( value > 0x7fffffffffffffffULL )
	{
		return ( ERROR_OBJECT_TOO_LARGE );
	}

	*size = value;

	return ( 0 );
}

// --
