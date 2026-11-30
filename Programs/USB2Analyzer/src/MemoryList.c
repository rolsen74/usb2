
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"

// --

static S32
Add_Memory_Row( struct List *list, const char *label, const struct USB2_MemoryPoolStats *pool,
	const struct USB2_MemoryPoolStats *pool_key )
{
	struct Node *row;

	char allocated[12];
	char in_use[12];
	char used_bytes[24];
	char reserved_bytes[24];

	allocated[0] = 0;
	in_use[0] = 0;
	used_bytes[0] = 0;
	reserved_bytes[0] = 0;

	if ( pool )
	{
		snprintf( allocated, sizeof( allocated ), "%lu", (unsigned long) pool->Allocated );

		snprintf( in_use, sizeof( in_use ), "%lu", (unsigned long) pool->InUse );

		snprintf( used_bytes, sizeof( used_bytes ), "%llu", (unsigned long long) pool->Bytes.InUse );

		snprintf( reserved_bytes, sizeof( reserved_bytes ), "%llu", (unsigned long long) pool->Bytes.Reserved );
	}

	row = AllocListBrowserNode( MEMORY_COLUMNS, LBNA_Flags, pool ? 0 : LBFLG_READONLY, LBNA_UserData, pool_key,
		LBNA_Column, 0, LBNCA_CopyText, TRUE, LBNCA_Text, label,
		LBNA_Column, 1, LBNCA_CopyText, TRUE, LBNCA_Text, allocated, LBNCA_HorizJustify, LCJ_RIGHT,
		LBNA_Column, 2, LBNCA_CopyText, TRUE, LBNCA_Text, in_use, LBNCA_HorizJustify, LCJ_RIGHT,
		LBNA_Column, 3, LBNCA_CopyText, TRUE, LBNCA_Text, used_bytes, LBNCA_HorizJustify, LCJ_RIGHT,
		LBNA_Column, 4, LBNCA_CopyText, TRUE, LBNCA_Text, reserved_bytes, LBNCA_HorizJustify, LCJ_RIGHT, TAG_END );

	if ( ! row )
	{
		return ( FALSE );
	}

	AddTail( list, row );

	return ( TRUE );
}

// --

static U64
Memory_Value( const struct USB2_MemoryPoolStats *pool, U32 column )
{
	switch ( column )
	{
		case MEMORY_COLUMN_ALLOCATED:
			return ( pool->Allocated );

		case MEMORY_COLUMN_IN_USE:
			return ( pool->InUse );

		case MEMORY_COLUMN_USED_BYTES:
			return ( pool->Bytes.InUse );

		default:
			return ( pool->Bytes.Reserved );
	}
}

// --

static S32
Compare_Memory_Pools( const struct USB2_MemoryPoolStats *a, const struct USB2_MemoryPoolStats *b, U32 column )
{
	U64 a_value;
	U64 b_value;

	if ( column == MEMORY_COLUMN_ALLOCATION )
	{
		return ( strcasecmp( a->Name, b->Name ) );
	}

	a_value = Memory_Value( a, column );

	b_value = Memory_Value( b, column );

	return ( ( a_value > b_value ) - ( a_value < b_value ) );
}

// --

S32
Build_Memory_List( struct List *list, const struct USB2_MemoryPoolStats *pools, U32 count, U32 column, S32 reverse )
{
	struct USB2_MemoryPoolStats total;
	const struct USB2_MemoryPoolStats *pool;
	const struct USB2_MemoryPoolStats **ordered;

	U32 index;
	U32 position;
	S32 compare;
	S32 complete;

	if ( ! count )
	{
		return ( Add_Memory_Row( list, "Memory usage unavailable", NULL, NULL ) );
	}

	ordered = NULL;
	complete = TRUE;

	memset( &total, 0, sizeof( total ) );

	for ( index = 0; index < count; index++ )
	{
		pool = &pools[index];
		total.Allocated += pool->Allocated;
		total.InUse += pool->InUse;
		total.Bytes.InUse += pool->Bytes.InUse;
		total.Bytes.Reserved += pool->Bytes.Reserved;
	}

	if ( ! Add_Memory_Row( list, "Tracked total", &total, NULL ) )
	{
		return ( FALSE );
	}

	if ( column < MEMORY_COLUMNS )
	{
		ordered = AllocVecTags( count * sizeof( *ordered ), TAG_END );

		if ( ! ordered )
		{
			return ( FALSE );
		}

		for ( index = 0; index < count; index++ )
		{
			pool = &pools[index];
			position = index;

			while ( position )
			{
				compare = Compare_Memory_Pools( ordered[position - 1], pool, column );

				if ( reverse ? ( compare >= 0 ) : ( compare <= 0 ) )
				{
					break;
				}

				ordered[position] = ordered[position - 1];
				position--;
			}

			ordered[position] = pool;
		}
	}

	for ( index = 0; index < count; index++ )
	{
		pool = ordered ? ordered[index] : &pools[index];

		if ( ! Add_Memory_Row( list, pool->Name, pool, pool ) )
		{
			complete = FALSE;
			break;
		}
	}

	if ( ordered )
	{
		FreeVec( ordered );
	}

	return ( complete );
}

// --
