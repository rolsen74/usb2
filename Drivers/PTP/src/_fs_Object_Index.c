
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
ObjectBucket( U32 handle )
{
	return ( ( handle ^ ( handle >> 16 ) ) % PTP_CACHED_BUCKETS );
}

// --

// cin_Gate protects the index. The filesystem owns every node it links.
void
_fs_Object_Track( struct CameraInfoNode *camera, struct FS_ObjNode *node )
{
	U32 bucket;

	bucket = ObjectBucket( node->on_Handle );
	node->on_CachedNext = camera->cin_CachedObjects[bucket];
	camera->cin_CachedObjects[bucket] = node;
}

// --

void
_fs_Object_Untrack( struct FS_ObjNode *node )
{
	struct CameraInfoNode *camera;
	struct FS_ObjNode **link;

	if ( ( ! node->on_Handle ) || ( ! node->on_CameraRoot ) )
	{
		return;
	}

	camera = node->on_CameraRoot->on_Camera;

	if ( ! camera )
	{
		return;
	}

	ObtainSemaphore( &camera->cin_Gate );

	link = &camera->cin_CachedObjects[ObjectBucket( node->on_Handle )];

	while ( ( *link ) && ( *link != node ) )
	{
		link = &( *link )->on_CachedNext;
	}

	if ( *link )
	{
		*link = node->on_CachedNext;
	}

	ReleaseSemaphore( &camera->cin_Gate );
}

// --

// Keep the revision on the cached object even if the bounded queues wrap.
void
_fs_Object_MarkChanged( struct CameraInfoNode *camera, const struct PTPObjectNotice *notice )
{
	struct FS_ObjNode *node;

	for ( node = camera->cin_CachedObjects[ObjectBucket( notice->Handle )] ; node ; node = node->on_CachedNext )
	{
		if ( node->on_Handle == notice->Handle )
		{
			node->on_ChangeSerial = notice->Serial;
		}
	}
}

// --
