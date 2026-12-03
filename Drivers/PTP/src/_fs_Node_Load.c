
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

static const U8 MonthDays[] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };

// --

static S32
DateDigits( const U8 *text, U32 count )
{
	U32 idx;
	S32 value;

	value = 0;

	for ( idx = 0; idx < count; idx++ )
	{
		if ( ( text[2 * idx] < '0' ) || ( text[2 * idx] > '9' ) || ( text[2 * idx + 1] ) )
		{
			return ( -1 );
		}

		value = value * 10 + text[2 * idx] - '0';
	}

	return ( value );
}

// --

static S32
LeapDays( S32 year )
{
	return ( year / 4 - year / 100 + year / 400 );
}

// --

static S32
ObjectDate( const U8 *text, U32 size, struct DateStamp *date )
{
	U32 capture_size;
	U32 length;
	U32 idx;
	U32 fraction;
	U32 precision;
	S32 digit;
	S32 year;
	S32 month;
	S32 day;
	S32 hour;
	S32 minute;
	S32 second;
	S32 zone_hour;
	S32 zone_minute;
	S32 zone;
	S32 days;
	S32 leap;
	S32 minutes;

	if ( ! size )
	{
		return ( FALSE );
	}

	capture_size = 1 + 2 * text[0];

	if ( ( capture_size >= size ) ||
		( ( capture_size > 1 ) && ( text[capture_size - 1] || text[capture_size - 2] ) ) )
	{
		return ( FALSE );
	}

	text += capture_size;
	size -= capture_size;
	length = *text++;

	if ( ( length < 16 ) || ( 2 * length > size - 1 ) )
	{
		return ( FALSE );
	}

	// The PTP string length includes the terminating UTF-16 code unit.
	length--;

	if ( ( text[2 * length] ) || ( text[2 * length + 1] ) || ( text[16] != 'T' ) || ( text[17] ) )
	{
		return ( FALSE );
	}

	year = DateDigits( text, 4 );

	month = DateDigits( text + 8, 2 );

	day = DateDigits( text + 12, 2 );

	hour = DateDigits( text + 18, 2 );

	minute = DateDigits( text + 22, 2 );

	second = DateDigits( text + 26, 2 );

	if ( ( year < 1 ) || ( month < 1 ) || ( month > 12 ) || ( day < 1 ) ||
		( hour < 0 ) || ( hour > 23 ) || ( minute < 0 ) || ( minute > 59 ) ||
		( second < 0 ) || ( second > 59 ) )
	{
		return ( FALSE );
	}

	leap = LeapDays( year ) - LeapDays( year - 1 );

	if ( day > MonthDays[month - 1] + ( month == 2 ? leap : 0 ) )
	{
		return ( FALSE );
	}

	idx = 15;
	fraction = 0;
	precision = 1;

	if ( ( idx < length ) && ( text[2 * idx] == '.' ) && ( ! text[2 * idx + 1] ) )
	{
		idx++;

		if ( ( idx == length ) || ( DateDigits( text + 2 * idx, 1 ) < 0 ) )
		{
			return ( FALSE );
		}

		for ( ; idx < length; idx++ )
		{
			digit = DateDigits( text + 2 * idx, 1 );

			if ( digit < 0 )
			{
				break;
			}

			if ( precision < 100 )
			{
				fraction = fraction * 10 + digit;
				precision *= 10;
			}
		}
	}

	zone = 0;

	if ( idx < length )
	{
		if ( text[2 * idx + 1] )
		{
			return ( FALSE );
		}

		if ( ( text[2 * idx] == 'Z' ) && ( length - idx == 1 ) )
		{
			zone = 0;
		}
		else if ( ( ( text[2 * idx] == '+' ) || ( text[2 * idx] == '-' ) ) && ( length - idx == 5 ) )
		{
			zone_hour = DateDigits( text + 2 * ( idx + 1 ), 2 );

			zone_minute = DateDigits( text + 2 * ( idx + 3 ), 2 );

			if ( ( zone_hour < 0 ) || ( zone_hour > 23 ) || ( zone_minute < 0 ) || ( zone_minute > 59 ) )
			{
				return ( FALSE );
			}

			zone = ( zone_hour * 60 + zone_minute ) * ( text[2 * idx] == '-' ? -1 : 1 );
		}
		else
		{
			return ( FALSE );
		}
	}

	days = ( year - 1978 ) * 365 + LeapDays( year - 1 ) - LeapDays( 1977 ) + day - 1;

	for ( idx = 1; idx < (U32) month; idx++ )
	{
		days += MonthDays[idx - 1] + ( idx == 2 ? leap : 0 );
	}

	minutes = hour * 60 + minute - zone;

	if ( minutes < 0 )
	{
		days--;
		minutes += 24 * 60;
	}
	else if ( minutes >= 24 * 60 )
	{
		days++;
		minutes -= 24 * 60;
	}

	if ( days < 0 )
	{
		return ( FALSE );
	}

	date->ds_Days = days;
	date->ds_Minute = minutes;
	date->ds_Tick = second * TICKS_PER_SECOND + fraction * TICKS_PER_SECOND / precision;

	return ( TRUE );
}

// --

static S32
AddObject( struct FS_Struct *fs, struct FS_ObjNode *parent, struct NameIndex *names, struct FS_ObjNode *previous, U32 id, S32 refresh, S32 reconcile )
{
	struct FS_ObjNode *node;
	struct FS_ObjNode *ancestor;
	struct CommandMessage request;
	struct DateStamp modified;

	U8 *data;
	U32 index;
	U32 length;
	U32 code;
	U64 size;
	U32 suffix;
	U32 parent_handle;
	U16 format;
	S32 has_date;
	S32 size_unknown;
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
	length = 53 + length * 2;

	has_date = ObjectDate( data + length, request.cm_Actual - length, &modified );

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

	size_unknown = FALSE;

	if ( ( format != PTP_Format_Association ) && ( size == 0xffffffffU ) )
	{
		// ObjectInfo keeps its 32-bit size in MTP. Ask for the 64-bit property.
		error = _ptp_Object_Size( parent, id, &size );
		size_unknown = error == ERROR_ACTION_NOT_KNOWN;

		if ( ( error ) && ( error != ERROR_ACTION_NOT_KNOWN ) )
		{
			FreeVec( unique );

			return ( error );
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

	if ( has_date )
	{
		node->on_Date = modified;
	}

	if ( format != 0x3001 )
	{
		node->on_Type = FSO_TYPE_FILE;
		node->on_File_Size = size;
		node->on_SizeUnknown = size_unknown;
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
	U32 now;
	S32 pending;
	S32 error;

	camera = node->on_CameraRoot->on_Camera;

	now = _fs_Storage_Time();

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
		*rescan = ( node->on_ReconcilePending ) || ( node->on_NoticeSerial < camera->cin_RescanSerial ) ||
			( ( ( ! camera->cin_EventsReliable ) || ( ! camera->cin_ObjectEvents ) ) && ( now - node->on_DirectoryChecked >= 3 ) );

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
	S32 refresh_error;
	S32 error;

	memset( &names, 0, sizeof( names ) );

	refresh_error = 0;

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

				if ( ( error ) && ( ! refresh_error ) )
				{
					refresh_error = error;
				}
			}
		}

		if ( ! refresh_error )
		{
			node->on_NoticeSerial = serial;
			node->on_CheckedSerial = serial;
		}

		return ( refresh_error );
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

		if ( ( error ) && ( ! refresh_error ) )
		{
			refresh_error = error;
		}

		error = 0;
	}

	if ( ( error ) && ( ! node->on_Loaded ) )
	{
		while(( child = (PTR) RemHead( & node->on_Content_List ) ))
		{
			_fs_Node_Delete( fs, child );
		}
	}
	else if ( ( ! error ) && ( ! refresh_error ) )
	{
		node->on_Loaded = TRUE;
		node->on_ReconcilePending = FALSE;

		node->on_DirectoryChecked = _fs_Storage_Time();
		node->on_NoticeSerial = serial;
		node->on_CheckedSerial = serial;
	}

done:

	FreeVec( names.Handles );

	FreeVec( names.Buckets );

	FreeVec( request.cm_Data );

	return ( error ? error : refresh_error );
}

// --
