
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

static U32
Read32( const U8 *data )
{
	return ( (U32) data[0] | ( (U32) data[1] << 8 ) | ( (U32) data[2] << 16 ) | ( (U32) data[3] << 24 ) );
}

// --

// This index exists only while a directory is being loaded under fs_Semaphore.
struct NameIndex
{
	struct FS_ObjNode **Buckets;
	struct FS_ObjNode **Handles;
	U32 Mask;
};

// --

static U32
NameBucket( const struct NameIndex *names, STR name, U32 length )
{
	U32 hash;
	U32 index;

	hash = 2166136261U;

	for ( index = 0 ; index < length ; index++ )
	{
		hash = ( hash ^ (U8)ToUpper( (U8)name[index] ) ) * 16777619U;
	}

	return ( hash & names->Mask );
}

// --

static void
IndexObject( struct NameIndex *names, struct FS_ObjNode *child )
{
	U32 bucket;

	if ( names->Buckets )
	{
		bucket = NameBucket( names, child->on_Name, child->on_NameLen );

		child->on_NameIndexNext = names->Buckets[bucket];
		names->Buckets[bucket] = child;
	}

	if ( names->Handles )
	{
		bucket = ( child->on_Handle ^ ( child->on_Handle >> 16 ) ) & names->Mask;
		child->on_HandleIndexNext = names->Handles[bucket];
		names->Handles[bucket] = child;
	}
}

// --

static struct FS_ObjNode *
FindHandle( const struct NameIndex *names, struct FS_ObjNode *parent, U32 id )
{
	struct FS_ObjNode *child;

	U32 bucket;

	if ( ( names ) && ( names->Handles ) )
	{
		bucket = ( id ^ ( id >> 16 ) ) & names->Mask;

		for ( child = names->Handles[bucket]; child; child = child->on_HandleIndexNext )
		{
			if ( child->on_Handle == id )
			{
				return ( child );
			}
		}
	}
	else
	{
		for ( child = (PTR)GetHead( &parent->on_Content_List ); child; child = (PTR)GetSucc( &child->on_Node ) )
		{
			if ( child->on_Handle == id )
			{
				return ( child );
			}
		}
	}

	return ( NULL );
}

// --

static struct FS_ObjNode *
FindIndexedName( struct NameIndex *names, struct FS_ObjNode *parent, STR name, U32 length )
{
	struct FS_ObjNode *child;

	if ( ! names->Buckets )
	{
		return ( _fs_Node_Find( parent, name, length ) );
	}

	for ( child = names->Buckets[NameBucket( names, name, length )] ; child ; child = child->on_NameIndexNext )
	{
		if ( ( child->on_NameLen == length ) && ( ! Strnicmp( child->on_Name, name, length ) ) )
		{
			return ( child );
		}
	}

	return ( NULL );
}

// --

static S32
PublishObject( struct FS_Struct *fs, struct FS_ObjNode *node, struct FS_ObjNode *previous, const struct CommandMessage *request )
{
	struct CameraInfoNode *camera;
	struct FS_ObjNode *parent;

	S32 error;

	parent = node->on_Parent_dir;
	camera = node->on_CameraRoot->on_Camera;
	error = 0;

	ObtainSemaphore( &camera->cin_Gate );

	if ( ( ! camera->cin_Online ) || ( request->cm_Generation != camera->cin_StorageGeneration ) ||
		( ! _fs_Object_Current( camera, parent, FALSE ) ) )
	{
		error = ERROR_DEVICE_NOT_MOUNTED;
	}
	else if ( ( node->on_ObjectSerial < camera->cin_RescanSerial ) ||
		( ! _fs_Object_Current( camera, node, TRUE ) ) )
	{
		error = ERROR_OBJECT_NOT_FOUND;
	}
	else
	{
		if ( previous )
		{
			_fs_Object_Retire( fs, previous );
		}

		_fs_Object_Track( camera, node );

		AddTail( &parent->on_Content_List, &node->on_Node );
	}

	ReleaseSemaphore( &camera->cin_Gate );

	if ( error )
	{
		_fs_Node_Delete( fs, node );
	}

	return ( error );
}

// --

static S32
AddObject( struct FS_Struct *fs, struct FS_ObjNode *parent, struct NameIndex *names, struct FS_ObjNode *previous, U32 id, S32 refresh, S32 reconcile )
{
	struct FS_ObjNode *node;
	struct FS_ObjNode *ancestor;
	struct CommandMessage request;

	U8 *data;
	U32 index;
	U32 length;
	U32 code;
	U32 size;
	U32 suffix;
	U32 parent_handle;
	U16 format;
	S32 error;
	char name[256];
	STR unique;

	for( ancestor = parent; ancestor; ancestor = ancestor->on_Parent_dir )
	{
		if ( ancestor->on_Handle == id )
		{
			return ( 0 );
		}
	}

	if ( ( refresh ) && ( ! previous ) && ( FindHandle( names, parent, id ) ) )
	{
		return ( 0 );
	}

	memset( & request, 0, sizeof( request ) );

	request.cm_Operation = PTP_Get_Object_Info;
	request.cm_ParameterCount = 1;
	request.cm_Parameters[0] = id;
	request.cm_Allocate = TRUE;
	request.cm_WantData = TRUE;
	request.cm_Limit = PTP_METADATA_LIMIT;

	error = _fs_Camera_Request_Node( parent, &request );

	if ( error )
	{
		FreeVec( request.cm_Data );

		return ( ( request.cm_Response == PTP_Response_InvalidHandle ) && ( ! reconcile ) ? 0 : error );
	}

	data = request.cm_Data;

	if ( request.cm_Actual < 53 )
	{
		FreeVec( data );

		return ( ERROR_OBJECT_WRONG_TYPE );
	}

	format = data[4] | ( (U16) data[5] << 8 );

	if ( refresh )
	{
		parent_handle = Read32( data + 38 );

		if ( parent_handle == 0xffffffffU )
		{
			parent_handle = 0;
		}

		if ( ( Read32( data ) != parent->on_Storage ) || ( parent_handle != parent->on_Handle ) )
		{
			if ( previous )
			{
				parent->on_ReconcilePending = TRUE;
			}

			FreeVec( data );

			return ( reconcile ? ERROR_OBJECT_NOT_FOUND : 0 );
		}
	}

	if ( ( previous ) && ( ( previous->on_Type != FSO_TYPE_FILE ) != ( format == 0x3001 ) ) )
	{
		parent->on_ReconcilePending = TRUE;

		FreeVec( data );

		return ( ERROR_OBJECT_WRONG_TYPE );
	}

	length = data[52];
	size = Read32( data + 8 );

	if ( ( 53 + length * 2 > request.cm_Actual ) || ( length && ( data[51 + length * 2] || data[52 + length * 2] ) ) )
	{
		FreeVec( data );

		return ( ERROR_OBJECT_WRONG_TYPE );
	}

	for( index = 0; index + 1 < length; index++ )
	{
		code = data[53 + index * 2] | ( (U32) data[54 + index * 2] << 8 );

		name[index] = ( ( code < 32 ) || ( code >= 255 ) || ( code == '/' ) || ( code == ':' ) ) ? '_' : code;
	}

	name[index] = 0;

	FreeVec( data );

	unique = NULL;
	node = index ? FindIndexedName( names, parent, name, index ) : NULL;

	if ( node == previous )
	{
		node = NULL;
	}

	if ( ( node ) && ( node->on_Handle == id ) )
	{
		return ( 0 );
	}

	if ( ( ! index ) || ( node ) )
	{
		// Reserve room for the handle and keep the camera filename within the DOS limit.
		name[235] = 0;
		suffix = 0;

		for( ;; )
		{
			if ( suffix )
			{
				unique = ASPrintf( "%08lx-%08lx-%s", id, suffix, index ? name : "Object" );
			}
			else
			{
				unique = ASPrintf( "%08lx-%s", id, index ? name : "Object" );
			}

			if ( ! unique )
			{
				return ( ERROR_NO_FREE_STORE );
			}

			node = FindIndexedName( names, parent, unique, strlen( unique ) );

			if ( ( ! node ) || ( node == previous ) )
			{
				break;
			}

			FreeVec( unique );

			if ( node->on_Handle == id )
			{
				return ( 0 );
			}

			suffix++;
		}
	}

	node = _fs_Node_CreateDir( fs, & error, unique ? unique : name );

	FreeVec( unique );

	if ( ! node )
	{
		return ( error );
	}

	node->on_Parent_dir = parent;
	node->on_CameraRoot = parent->on_CameraRoot;
	node->on_StorageRoot = parent->on_StorageRoot;
	node->on_Storage = parent->on_Storage;
	node->on_Handle = id;
	node->on_ObjectSerial = request.cm_ObjectSerial;
	node->on_Depth = parent->on_Depth + 1;

	if ( format != 0x3001 )
	{
		node->on_Type = FSO_TYPE_FILE;
		node->on_File_Size = size;
	}

	error = PublishObject( fs, node, previous, &request );

	if ( ! error )
	{
		IndexObject( names, node );
	}

	return ( error );
}

// --

static S32
DirectoryNotices( struct FS_ObjNode *node, U64 *serial, struct PTPObjectNotice *notices, U32 *count, S32 *rescan )
{
	struct CameraInfoNode *camera;
	struct FS_ObjNode *child;
	const struct PTPObjectNotice *notice;

	U32 idx;
	S32 pending;
	S32 error;

	camera = node->on_CameraRoot->on_Camera;
	*count = 0;
	*rescan = FALSE;

	ObtainSemaphore( &camera->cin_Gate );

	pending = ( camera->cin_PendingNoticeCount != 0 ) || ( camera->cin_ResolvingNotice.Serial != 0 );

	ReleaseSemaphore( &camera->cin_Gate );

	if ( ( node->on_Loaded ) && ( pending ) )
	{
		error = _fs_Camera_Fence( node );

		if ( error == ERROR_DEVICE_NOT_MOUNTED )
		{
			return ( error );
		}
	}

	ObtainSemaphore( &camera->cin_Gate );

	*serial = camera->cin_ResolvedSerial;

	if ( node->on_Loaded )
	{
		*rescan = ( node->on_ReconcilePending ) || ( node->on_NoticeSerial < camera->cin_RescanSerial );

		for ( idx = 0; idx < camera->cin_ObjectNoticeCount; idx++ )
		{
			notice = &camera->cin_ObjectNotices[idx];

			if ( notice->Serial <= node->on_NoticeSerial )
			{
				continue;
			}

			if ( notice->Kind == PTP_NOTICE_REMOVED )
			{
				notices[( *count )++] = *notice;
			}
			else if ( ( notice->Storage == node->on_Storage ) && ( notice->Parent == node->on_Handle ) )
			{
				if ( notice->Kind == PTP_NOTICE_CHANGED )
				{
					child = FindHandle( NULL, node, notice->Handle );

					if ( ( child ) && ( child->on_ObjectSerial >= notice->Serial ) )
					{
						continue;
					}

					if ( ( ! child ) || ( ( child->on_Type != FSO_TYPE_FILE ) != ( notice->Format == 0x3001 ) ) )
					{
						*rescan = TRUE;
					}
				}

				notices[( *count )++] = *notice;
			}
		}

		for ( child = (PTR)GetHead( &node->on_Content_List ); ( child ) && ( ! *rescan ); child = (PTR)GetSucc( &child->on_Node ) )
		{
			if ( ( child->on_ChangeSerial <= child->on_ObjectSerial ) || ( child->on_ChangeSerial > *serial ) )
			{
				continue;
			}

			for ( idx = 0; idx < *count; idx++ )
			{
				notice = &notices[idx];

				if ( ( notice->Kind == PTP_NOTICE_CHANGED ) && ( notice->Handle == child->on_Handle ) &&
					( notice->Serial == child->on_ChangeSerial ) )
				{
					break;
				}
			}

			if ( idx == *count )
			{
				*rescan = TRUE;
			}
		}
	}

	ReleaseSemaphore( &camera->cin_Gate );

	return ( 0 );
}

// --

static void
RemoveObject( struct FS_Struct *fs, struct FS_ObjNode *parent, const struct PTPObjectNotice *notice )
{
	struct FS_ObjNode *child;
	struct FS_ObjNode *next;

	for ( child = (PTR)GetHead( &parent->on_Content_List ); child; child = next )
	{
		next = (PTR)GetSucc( &child->on_Node );

		if ( ( ! child->on_Pending ) && ( child->on_Handle == notice->Handle ) && ( child->on_ObjectSerial < notice->Serial ) )
		{
			_fs_Object_Retire( fs, child );
		}
	}
}

// --

static int
CompareHandles( const void *left, const void *right )
{
	U32 first;
	U32 second;

	first = *(const U32 *) left;
	second = *(const U32 *) right;

	return ( ( first > second ) - ( first < second ) );
}

// --

static S32
ReconcileHandles( struct FS_Struct *fs, struct FS_ObjNode *node, struct CommandMessage *request,
	U32 count, const struct PTPObjectNotice *notices, U32 notice_count )
{
	struct CameraInfoNode *camera;
	struct FS_ObjNode *child;
	struct FS_ObjNode *next;
	struct FS_ObjNode *ancestor;

	U32 *handles;
	U32 idx;

	if ( request->cm_Actual != 4 + count * 4 )
	{
		return ( ERROR_OBJECT_WRONG_TYPE );
	}

	handles = (PTR)( request->cm_Data + 4 );

	for ( idx = 0; idx < count; idx++ )
	{
		handles[idx] = Read32( (const U8 *) &handles[idx] );

		if ( ( ! handles[idx] ) || ( handles[idx] == 0xffffffffU ) )
		{
			return ( ERROR_OBJECT_WRONG_TYPE );
		}

		for ( ancestor = node; ancestor; ancestor = ancestor->on_Parent_dir )
		{
			if ( handles[idx] == ancestor->on_Handle )
			{
				return ( ERROR_OBJECT_WRONG_TYPE );
			}
		}
	}

	qsort( handles, count, sizeof( *handles ), CompareHandles );

	for ( idx = 1; idx < count; idx++ )
	{
		if ( handles[idx] == handles[idx - 1] )
		{
			return ( ERROR_OBJECT_WRONG_TYPE );
		}
	}

	camera = node->on_CameraRoot->on_Camera;

	ObtainSemaphore( &camera->cin_Gate );

	if ( ( ! camera->cin_Online ) || ( request->cm_Generation != camera->cin_StorageGeneration ) ||
		( ! _fs_Object_Current( camera, node, TRUE ) ) )
	{
		ReleaseSemaphore( &camera->cin_Gate );

		return ( ERROR_DEVICE_NOT_MOUNTED );
	}

	for ( idx = 0; idx < notice_count; idx++ )
	{
		if ( notices[idx].Kind == PTP_NOTICE_REMOVED )
		{
			RemoveObject( fs, node, &notices[idx] );
		}
	}

	for ( idx = 0; idx < camera->cin_LostRemovalCount; idx++ )
	{
		RemoveObject( fs, node, &camera->cin_LostRemovals[idx] );
	}

	for ( child = (PTR)GetHead( &node->on_Content_List ); child; child = next )
	{
		next = (PTR)GetSucc( &child->on_Node );

		// When removal history is lost, even a present handle may identify a new object.
		if ( ( ! child->on_Pending ) &&
			( ( child->on_ChangeSerial > child->on_ObjectSerial ) ||
			  ( ( child->on_ObjectSerial < camera->cin_LostRemovalSerial ) &&
				( node->on_NoticeSerial < camera->cin_LostRemovalSerial ) ) ||
			  ( ! bsearch( &child->on_Handle, handles, count, sizeof( *handles ), CompareHandles ) ) ) )
		{
			_fs_Object_Retire( fs, child );
		}
	}

	ReleaseSemaphore( &camera->cin_Gate );

	return ( 0 );
}

// --

S32
_fs_Node_Load( struct FS_Struct *fs, struct FS_ObjNode *node )
{
	struct FS_ObjNode *child;
	struct CommandMessage request;
	struct NameIndex names;
	struct PTPObjectNotice notices[PTP_MAX_OBJECT_NOTICES];

	U32 count;
	U32 index;
	U32 id;
	U32 buckets;
	U32 notice_count;
	U32 newer;
	U64 serial;
	S32 rescan;
	S32 retry;
	S32 error;

	memset( &names, 0, sizeof( names ) );

	retry = FALSE;

	if ( ! node->on_CameraRoot )
	{
		return ( 0 );
	}

	if ( ! _fs_Node_Online( node ) )
	{
		return ( ERROR_DEVICE_NOT_MOUNTED );
	}

	if ( node == node->on_CameraRoot )
	{
		return ( _fs_Storage_Load( fs, node ) );
	}

	error = DirectoryNotices( node, &serial, notices, &notice_count, &rescan );

	if ( error )
	{
		return ( error );
	}

	if ( ( node->on_Loaded ) && ( ! rescan ) )
	{
		for ( index = 0; index < notice_count; index++ )
		{
			if ( notices[index].Kind == PTP_NOTICE_REMOVED )
			{
				RemoveObject( fs, node, &notices[index] );
			}
			else
			{
				for ( newer = index + 1; newer < notice_count; newer++ )
				{
					if ( ( notices[newer].Handle == notices[index].Handle ) &&
						( ( notices[index].Kind == PTP_NOTICE_ADDED ) || ( notices[newer].Kind != PTP_NOTICE_ADDED ) ) )
					{
						break;
					}
				}

				if ( newer < notice_count )
				{
					continue;
				}

				child = NULL;

				if ( notices[index].Kind == PTP_NOTICE_CHANGED )
				{
					child = FindHandle( &names, node, notices[index].Handle );
				}

				error = AddObject( fs, node, &names, child, notices[index].Handle, TRUE, notices[index].Kind == PTP_NOTICE_CHANGED );

				if ( error == ERROR_DEVICE_NOT_MOUNTED )
				{
					return ( error );
				}

				retry |= error != 0;
			}
		}

		if ( ! retry )
		{
			node->on_NoticeSerial = serial;
			node->on_CheckedSerial = serial;
		}

		return ( 0 );
	}

	if ( node->on_Depth >= PTP_MAX_DEPTH )
	{
		return ( ERROR_OBJECT_WRONG_TYPE );
	}

	memset( & request, 0, sizeof( request ) );

	request.cm_Allocate = TRUE;
	request.cm_WantData = TRUE;
	request.cm_Limit = PTP_METADATA_LIMIT;

	request.cm_Operation = PTP_Get_Object_Handles;
	request.cm_ParameterCount = 3;
	request.cm_Parameters[0] = node->on_Storage;
	request.cm_Parameters[2] = node->on_Handle ? node->on_Handle : 0xffffffffU;

	error = _fs_Camera_Request_Node( node, &request );

	if ( error )
	{
		goto done;
	}

	if ( request.cm_Actual < 4 )
	{
		error = ERROR_OBJECT_WRONG_TYPE;
		goto done;
	}

	count = Read32( request.cm_Data );

	if ( count > ( request.cm_Actual - 4 ) / 4 )
	{
		error = ERROR_OBJECT_WRONG_TYPE;
		goto done;
	}

	if ( rescan )
	{
		node->on_ReconcilePending = TRUE;

		error = ReconcileHandles( fs, node, &request, count, notices, notice_count );

		if ( error )
		{
			goto done;
		}

		node->on_CheckedSerial = serial;
	}

	if ( ( count > 16 ) || ( rescan ) )
	{
		for ( buckets = 16 ; ( buckets < count ) && ( buckets < 4096 ) ; buckets <<= 1 )
		{
		}

		names.Mask = buckets - 1;

		names.Buckets = AllocVecTags( buckets * sizeof( names.Buckets[0] ), AVT_Clear, 0, TAG_END );

		if ( rescan )
		{
			names.Handles = AllocVecTags( buckets * sizeof( names.Handles[0] ), AVT_Clear, 0, TAG_END );
		}

		for ( child = (PTR)GetHead( &node->on_Content_List ) ; child ; child = (PTR)GetSucc( &child->on_Node ) )
		{
			IndexObject( &names, child );
		}
	}

	for ( index = 0 ; index < count ; index++ )
	{
		id = rescan ? ((const U32 *) ( request.cm_Data + 4 ))[index] : Read32( request.cm_Data + 4 + index * 4 );

		if ( ( ! id ) || ( id == 0xffffffffU ) )
		{
			continue;
		}

		error = AddObject( fs, node, &names, NULL, id, node->on_Loaded, rescan );

		if ( ( error ) && ( ( ! node->on_Loaded ) || ( error == ERROR_DEVICE_NOT_MOUNTED ) ) )
		{
			break;
		}

		retry |= error != 0;
		error = 0;
	}

	if ( ( error ) && ( ! node->on_Loaded ) )
	{
		while(( child = (PTR) RemHead( & node->on_Content_List ) ))
		{
			_fs_Node_Delete( fs, child );
		}
	}
	else if ( ( ! error ) && ( ! retry ) )
	{
		node->on_Loaded = TRUE;
		node->on_ReconcilePending = FALSE;
		node->on_NoticeSerial = serial;
		node->on_CheckedSerial = serial;
	}

done:

	FreeVec( names.Handles );

	FreeVec( names.Buckets );

	FreeVec( request.cm_Data );

	if ( ( node->on_Loaded ) && ( error != ERROR_DEVICE_NOT_MOUNTED ) )
	{
		error = 0;
	}

	return ( error );
}

// --
