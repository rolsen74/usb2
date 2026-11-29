
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "DFU.h"

// --

static BOOL
DFU_Poll( struct DFUTarget *target, BOOL final )
{
	U8 status[6];
	U32 milliseconds;
	U32 remaining;
	U32 polls;

	remaining = 120000;

	for( polls = 0; polls < 256; polls++ )
	{
		if ( ( CheckSignal( SIGBREAKF_CTRL_C ) ) ||
			( DFU_Control( target, TRUE, DFU_GETSTATUS, 0, status, sizeof( status ), FALSE ) < 0 ) )
		{
			return ( FALSE );
		}

		if ( ( status[0] ) || ( status[4] == DFU_ERROR ) )
		{
			FPrintf( ErrorOutput(), "DFU status $%02lx in state %lu.\n", (U32) status[0], (U32) status[4] );

			return ( FALSE );
		}

		if ( ( ! final ) && ( status[4] == DFU_DNLOAD_IDLE ) )
		{
			return ( TRUE );
		}

		if ( ( final ) && ( status[4] == DFU_IDLE ) )
		{
			return ( TRUE );
		}

		if ( ( final ) && ( status[4] == DFU_MANIFEST_WAIT_RESET ) )
		{
			Printf( "The device accepted the firmware and is waiting for reset.\n" );

			return ( TRUE );
		}

		if ( ( final ) && ( status[4] == DFU_MANIFEST ) && ( ! ( target->Attributes & DFU_MANIFEST_TOLERANT ) ) )
		{
			Printf( "The device entered manifestation. Verify its firmware after it restarts.\n" );

			return ( TRUE );
		}

		if ( ( ( ! final ) && ( status[4] != DFU_DNBUSY ) && ( status[4] != DFU_DNLOAD_SYNC ) ) ||
			( ( final ) && ( status[4] != DFU_MANIFEST ) && ( status[4] != DFU_MANIFEST_SYNC ) ) )
		{
			FPrintf( ErrorOutput(), "Unexpected DFU state %lu.\n", (U32) status[4] );

			return ( FALSE );
		}

		milliseconds = (U32) status[1] | ( (U32) status[2] << 8 ) | ( (U32) status[3] << 16 );

		if ( milliseconds > remaining )
		{
			break;
		}

		remaining -= milliseconds;

		Delay( ( milliseconds * TICKS_PER_SECOND + 999 ) / 1000 );
	}

	FPrintf( ErrorOutput(), "Timed out waiting for a DFU state change.\n" );

	return ( FALSE );
}

// --

BOOL
DFU_Download( struct DFUTarget *target, const char *path )
{
	U8 *image;
	U32 size;
	U32 offset;
	U16 block;
	U16 length;
	BOOL result;

	if ( ! ( target->Attributes & DFU_CAN_DOWNLOAD ) )
	{
		FPrintf( ErrorOutput(), "This DFU target does not advertise firmware download.\n" );

		return ( FALSE );
	}

	image = DFU_LoadImage( target, path, & size );

	if ( ! image )
	{
		FPrintf( ErrorOutput(), "Could not read a matching firmware image with a valid DFU suffix and CRC.\n" );

		return ( FALSE );
	}

	block = 0;
	offset = 0;
	result = FALSE;

	if ( ! DFU_Ready( target ) )
	{
		goto bailout;
	}

	while( offset < size )
	{
		length = size - offset < target->TransferSize ? size - offset : target->TransferSize;

		if ( ( CheckSignal( SIGBREAKF_CTRL_C ) ) ||
			( DFU_Control( target, FALSE, DFU_DNLOAD, block, image + offset, length, FALSE ) < 0 ) ||
			( ! DFU_Poll( target, FALSE ) ) )
		{
			goto bailout;
		}

		offset += length;
		block++;
	}

	if ( ! CheckSignal( SIGBREAKF_CTRL_C ) )
	{
		result = ( ( DFU_Control( target, FALSE, DFU_DNLOAD, block, NULL, 0, FALSE ) == 0 ) &&
			( DFU_Poll( target, TRUE ) ) );
	}

bailout:
	FreeVec( image );

	return ( result );
}

// --
