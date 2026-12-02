
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"

// --

static void
AddStorageSpace( struct FS_StorageSpace *sum, const struct FS_StorageSpace *space )
{
	sum->Capacity += MIN( space->Capacity, UINT64_MAX - sum->Capacity );
	sum->Free += MIN( space->Free, UINT64_MAX - sum->Free );
}

// --

static void
CameraStorageSpace( struct FS_Struct *fs, struct FS_ObjNode *root, struct FS_StorageSpace *sum )
{
	struct CameraInfoNode *camera;
	struct FS_ObjNode *store;
	struct FS_StorageSpace camera_space;

	U32 now;

	camera = root->on_Camera;
	camera_space.Capacity = 0;
	camera_space.Free = 0;

	if ( ( ! camera->cin_CanReadStorageInfo ) || ( ! _fs_Node_Online( root ) ) ||
		( _fs_Storage_Load( fs, root ) ) )
	{
		return;
	}

	now = _fs_Storage_Time();

	for( store = (PTR) GetHead( &root->on_Content_List ); store; store = (PTR) GetSucc( &store->on_Node ) )
	{
		if ( ( store->on_StorageRoot != store ) || ( store->on_StorageRemoved ) ||
			( ( camera->cin_Apple ) && ( store->on_Storage == 0xfeedfaceU ) ) )
		{
			continue;
		}

		if ( now - store->on_StorageChecked >= 2 )
		{
			_fs_Storage_Info( camera, store, store->on_Storage, &store->on_StorageSpace, NULL, NULL );

			store->on_StorageChecked = now;
		}

		AddStorageSpace( &camera_space, &store->on_StorageSpace );
	}

	ObtainSemaphore( &camera->cin_Gate );

	if ( ( camera->cin_Online ) && ( root->on_StorageGeneration == camera->cin_StorageGeneration ) )
	{
		AddStorageSpace( sum, &camera_space );
	}

	ReleaseSemaphore( &camera->cin_Gate );
}

// --

static void
StoreBlockCounts( struct InfoData *info, const struct FS_StorageSpace *space )
{
	U64 blocks;
	U64 free_blocks;
	U32 block_size;

	block_size = info->id_BytesPerBlock;

	while( ( space->Capacity / block_size > UINT32_MAX ) && ( block_size < 0x80000000U ) )
	{
		block_size *= 2;
	}

	if ( space->Capacity / block_size > UINT32_MAX )
	{
		block_size = UINT32_MAX;
	}

	blocks = MIN( space->Capacity / block_size, UINT32_MAX );
	free_blocks = MIN( space->Free / block_size, blocks );

	info->id_BytesPerBlock = block_size;
	info->id_NumBlocks = blocks;
	info->id_NumBlocksUsed = blocks - free_blocks;
}

// --

LONG
_fs__FSDeviceInfoData( struct FSVP *vp, LONG *res2, struct InfoData *info )
{
	struct FS_Struct *fs;
	struct FS_ObjNode *root;
	struct FS_StorageSpace space;

	fs = vp->FSV.FSPrivate;
	space.Capacity = 0;
	space.Free = 0;

	memset( info, 0, sizeof( *info ) );

	info->id_DiskState = ID_DISKSTATE_WRITE_PROTECTED;
	info->id_BytesPerBlock = 512;
	info->id_DiskType = fs->fs_VolumeNode->vn_DiskType;
	info->id_VolumeNode = MKBADDR( fs->fs_VolumeNode );

	ObtainSemaphore( & fs->fs_Semaphore );

	for( root = (PTR) GetHead( & fs->fs_RootNode->on_Content_List ); root;
		root = (PTR) GetSucc( & root->on_Node ) )
	{
		if ( root->on_Camera )
		{
			if ( root->on_Camera->cin_CanUpload )
			{
				info->id_DiskState = ID_DISKSTATE_VALIDATED;
			}

			CameraStorageSpace( fs, root, &space );
		}
	}

	ReleaseSemaphore( & fs->fs_Semaphore );

	StoreBlockCounts( info, &space );

	if ( res2 )
	{
		*res2 = 0;
	}

	return ( DOSTRUE );
}

// --
