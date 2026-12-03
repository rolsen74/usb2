
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"

// --

static U32
DaysInYear( U32 year )
{
	return ( 365 + ( ( ! ( year % 4 ) ) && ( ( year % 100 ) || ( ! ( year % 400 ) ) ) ) );
}

// --

LONG
_fs__FSSetDate( struct FSVP *vp, LONG *res2, struct Lock *relative, const char *path, const struct DateStamp *date )
{
	struct FS_Struct *fs;
	struct FS_ObjNode *node;
	struct CameraInfoNode *camera;
	struct CommandMessage request;

	static const U8 month_days[] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
	STR text;
	U8 property[33];
	U32 days;
	U32 year;
	U32 month;
	U32 length;
	U32 index;
	S32 error;

	fs = vp->FSV.FSPrivate;
	error = ERROR_BAD_NUMBER;
	text = NULL;

	ObtainSemaphore( &fs->fs_Semaphore );

	if ( ! fs->fs_Running )
	{
		error = ERROR_DEVICE_NOT_MOUNTED;
		goto done;
	}

	if ( ( ! date ) || ( date->ds_Days < 0 ) || ( date->ds_Days >= 2930000 ) ||
		( date->ds_Minute < 0 ) || ( date->ds_Minute >= 1440 ) ||
		( date->ds_Tick < 0 ) || ( date->ds_Tick >= TICKS_PER_SECOND * 60 ) )
	{
		goto done;
	}

	node = _fs_Node_Locate_Rel( fs, &error, (PTR) relative, (STR) path );

	if ( ! node )
	{
		goto done;
	}

	if ( ! node->on_Handle )
	{
		error = ERROR_OBJECT_WRONG_TYPE;
		goto done;
	}

	camera = node->on_CameraRoot->on_Camera;

	if ( ! ( __atomic_load_n( &camera->cin_Capabilities, __ATOMIC_RELAXED ) & PTP_CAP_SET_PROP ) )
	{
		error = ERROR_ACTION_NOT_KNOWN;
		goto done;
	}

	error = _fs_Storage_CheckAccess( node, FALSE );

	if ( error )
	{
		goto done;
	}

	days = date->ds_Days;

	for ( year = 1978; ( year <= 9999 ) && ( days >= DaysInYear( year ) ); year++ )
	{
		days -= DaysInYear( year );
	}

	if ( year > 9999 )
	{
		error = ERROR_BAD_NUMBER;
		goto done;
	}

	for ( month = 0; month < 11; month++ )
	{
		length = month_days[month] + ( ( month == 1 ) && ( DaysInYear( year ) == 366 ) );

		if ( days < length )
		{
			break;
		}

		days -= length;
	}

	text = ASPrintf( "%04lu%02lu%02luT%02lu%02lu%02lu", year, month + 1, days + 1,
		(U32) date->ds_Minute / 60, (U32) date->ds_Minute % 60, (U32) date->ds_Tick / TICKS_PER_SECOND );

	if ( ! text )
	{
		error = ERROR_NO_FREE_STORE;
		goto done;
	}

	memset( property, 0, sizeof( property ) );

	property[0] = 16;

	for ( index = 0; index < 15; index++ )
	{
		property[1 + 2 * index] = text[index];
	}

	memset( &request, 0, sizeof( request ) );

	request.cm_Operation = PTP_MTP_SetObjectPropValue;
	request.cm_ParameterCount = 2;
	request.cm_Parameters[0] = node->on_Handle;
	request.cm_Parameters[1] = PTP_MTP_DateModified;
	request.cm_Data = property;
	request.cm_Limit = sizeof( property );
	request.cm_SendData = TRUE;

	error = _fs_Camera_Request_Node( node, &request );

	if ( request.cm_Response == PTP_Response_OK )
	{
		node->on_Date = *date;
		node->on_Parent_dir->on_ReconcilePending = TRUE;
		error = 0;
	}

done:

	FreeVec( text );

	ReleaseSemaphore( &fs->fs_Semaphore );

	if ( res2 )
	{
		*res2 = error;
	}

	return ( error ? DOSFALSE : DOSTRUE );
}

// --
