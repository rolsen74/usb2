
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
_ptp_Object_Property_Writable( struct FS_ObjNode *node, U16 code )
{
	struct CameraInfoNode *camera;
	struct CommandMessage request;

	const U8 *data;
	U32 capabilities;
	U32 count;
	U32 index;
	S32 error;

	camera = node->on_CameraRoot->on_Camera;
	capabilities = __atomic_load_n( &camera->cin_Capabilities, __ATOMIC_RELAXED );

	if ( ! ( capabilities & PTP_CAP_SET_PROP ) )
	{
		return ( ERROR_ACTION_NOT_KNOWN );
	}

	if ( capabilities & PTP_CAP_GET_PROPS_SUPPORTED )
	{
		memset( &request, 0, sizeof( request ) );

		request.cm_Operation = PTP_MTP_GetObjectPropsSupported;
		request.cm_ParameterCount = 1;
		request.cm_Parameters[0] = node->on_Format;
		request.cm_WantData = TRUE;
		request.cm_Allocate = TRUE;
		request.cm_Limit = PTP_METADATA_LIMIT;

		error = _fs_Camera_Request_Node( node, &request );

		data = request.cm_Data;

		if ( ! error )
		{
			error = ERROR_OBJECT_WRONG_TYPE;

			if ( request.cm_Actual >= 4 )
			{
				memcpy( &count, data, sizeof( count ) );

				count = LE_SWAP32( count );

				if ( ( !( request.cm_Actual & 1 ) ) && ( count == ( request.cm_Actual - 4 ) / 2 ) )
				{
					error = ERROR_ACTION_NOT_KNOWN;

					for ( index = 0; index < count; index++ )
					{
						if ( code == ( data[4 + index * 2] | ( (U16) data[5 + index * 2] << 8 ) ) )
						{
							error = 0;
							break;
						}
					}
				}
			}
		}

		FreeVec( request.cm_Data );

		if ( ( error ) && ( request.cm_Response != PTP_Response_Unsupported ) )
		{
			return ( error );
		}
	}

	if ( ! ( capabilities & PTP_CAP_GET_PROP_DESC ) )
	{
		return ( 0 );
	}

	memset( &request, 0, sizeof( request ) );

	request.cm_Operation = PTP_MTP_GetObjectPropDesc;
	request.cm_ParameterCount = 2;
	request.cm_Parameters[0] = code;
	request.cm_Parameters[1] = node->on_Format;
	request.cm_WantData = TRUE;
	request.cm_Allocate = TRUE;
	request.cm_Limit = PTP_METADATA_LIMIT;

	error = _fs_Camera_Request_Node( node, &request );

	data = request.cm_Data;

	if ( ! error )
	{
		if ( ( request.cm_Actual < 11 ) || ( ( data[0] | ( (U16) data[1] << 8 ) ) != code ) ||
			( data[2] != 0xff ) || ( data[3] != 0xff ) || ( data[4] > 1 ) )
		{
			error = ERROR_OBJECT_WRONG_TYPE;
		}
		else if ( ! data[4] )
		{
			error = ERROR_WRITE_PROTECTED;
		}
	}

	FreeVec( request.cm_Data );

	return ( request.cm_Response == PTP_Response_Unsupported ? 0 : error );
}

// --
