
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"
#include <stdlib.h>

// --

enum
{
	MTP_STORAGE = 1,
	MTP_PARENT = 2,
	MTP_FORMAT = 4,
	MTP_SIZE = 8,
	MTP_NAME = 16,
	MTP_DATE = 32,
	MTP_REQUIRED = MTP_STORAGE | MTP_PARENT | MTP_FORMAT | MTP_SIZE | MTP_NAME | MTP_DATE,
};

// --

static U32
Read32( const U8 *data )
{
	return ( (U32) data[0] | ( (U32) data[1] << 8 ) | ( (U32) data[2] << 16 ) | ( (U32) data[3] << 24 ) );
}

// --

static int
CompareObject( const void *left, const void *right )
{
	const struct FS_MTPObject *a;
	const struct FS_MTPObject *b;

	a = left;
	b = right;

	return ( ( a->Handle > b->Handle ) - ( a->Handle < b->Handle ) );
}

// --

const struct FS_MTPObject *
_ptp_Directory_Object( const struct FS_MTPObject *objects, U32 count, U32 handle )
{
	const struct FS_MTPObject *entry;
	struct FS_MTPObject key;

	key.Handle = handle;

	entry = bsearch( &key, objects, count, sizeof( *objects ), CompareObject );

	return ( ( ( entry ) && ( ( entry->Fields & MTP_REQUIRED ) == MTP_REQUIRED ) ) ? entry : NULL );
}

// --

static U32
PropertyLength( const U8 *data, U32 remaining, U16 type )
{
	U32 scalar;
	U32 width;
	U32 count;

	if ( type == PTP_MTP_TypeString )
	{
		return ( remaining ? 1 + 2 * data[0] : 0 );
	}

	scalar = type & ~0x4000U;

	if ( ( ! scalar ) || ( scalar > 10 ) )
	{
		return ( 0 );
	}

	width = 1U << ( ( scalar - 1 ) / 2 );

	if ( ! ( type & 0x4000 ) )
	{
		return ( width );
	}

	if ( remaining < 4 )
	{
		return ( 0 );
	}

	count = Read32( data );

	return ( count <= ( remaining - 4 ) / width ? 4 + width * count : 0 );
}

// --

static S32
SaveProperty( struct FS_MTPObject *object, const U8 *data, U16 code, U16 type, U32 length )
{
	U32 bit;

	bit = 0;

	switch ( code )
	{
		case PTP_MTP_StorageID:
			if ( type != 0x0006 )
			{
				return ( FALSE );
			}

			object->Storage = Read32( data );
			bit = MTP_STORAGE;
			break;
		case PTP_MTP_ParentObject:
			if ( type != 0x0006 )
			{
				return ( FALSE );
			}

			object->Parent = Read32( data );
			bit = MTP_PARENT;
			break;
		case PTP_MTP_ObjectFormat:
			if ( type != 0x0004 )
			{
				return ( FALSE );
			}

			object->Format = data[0] | ( (U16) data[1] << 8 );
			bit = MTP_FORMAT;
			break;
		case PTP_MTP_ObjectSize:
			if ( type != PTP_MTP_TypeU64 )
			{
				return ( FALSE );
			}

			object->Size = ( (U64) Read32( data + 4 ) << 32 ) | Read32( data );
			bit = MTP_SIZE;
			break;
		case PTP_MTP_ObjectFileName:
		case PTP_MTP_DateModified:
			if ( ( type != PTP_MTP_TypeString ) ||
				( ( data[0] ) && ( data[length - 2] || data[length - 1] ) ) )
			{
				return ( FALSE );
			}

			if ( code == PTP_MTP_ObjectFileName )
			{
				object->Name = data;
				bit = MTP_NAME;
			}
			else
			{
				object->Date = data;
				bit = MTP_DATE;
			}
			break;
	}

	if ( object->Fields & bit )
	{
		return ( FALSE );
	}

	object->Fields |= bit;

	return ( TRUE );
}

// --

S32
_ptp_Directory_Properties( struct FS_ObjNode *parent, struct CommandMessage *request,
	struct FS_MTPObject *objects, U32 count )
{
	struct FS_MTPObject *object;
	struct FS_MTPObject key;

	const U8 *data;
	U32 remaining;
	U32 records;
	U32 length;
	U16 code;
	U16 type;
	S32 error;

	qsort( objects, count, sizeof( *objects ), CompareObject );

	request->cm_Operation = PTP_MTP_GetObjectPropList;
	request->cm_ParameterCount = 5;
	request->cm_Parameters[0] = parent->on_Handle;
	request->cm_Parameters[2] = UINT32_MAX;
	request->cm_Parameters[4] = 1;
	request->cm_WantData = TRUE;
	request->cm_Allocate = TRUE;
	request->cm_Limit = PTP_METADATA_LIMIT;

	error = _fs_Camera_Request_Node( parent, request );

	if ( error )
	{
		return ( error );
	}

	if ( request->cm_Actual < 4 )
	{
		return ( ERROR_OBJECT_WRONG_TYPE );
	}

	data = request->cm_Data;

	records = Read32( data );

	data += 4;
	remaining = request->cm_Actual - 4;

	while ( records-- )
	{
		if ( remaining < 8 )
		{
			return ( ERROR_OBJECT_WRONG_TYPE );
		}

		key.Handle = Read32( data );

		code = data[4] | ( (U16) data[5] << 8 );
		type = data[6] | ( (U16) data[7] << 8 );
		data += 8;
		remaining -= 8;

		length = PropertyLength( data, remaining, type );

		if ( ( ! length ) || ( length > remaining ) )
		{
			return ( ERROR_OBJECT_WRONG_TYPE );
		}

		object = bsearch( &key, objects, count, sizeof( *objects ), CompareObject );

		if ( ( object ) && ( ! SaveProperty( object, data, code, type, length ) ) )
		{
			return ( ERROR_OBJECT_WRONG_TYPE );
		}

		data += length;
		remaining -= length;
	}

	return ( remaining ? ERROR_OBJECT_WRONG_TYPE : 0 );
}

// --
