
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "DFU.h"

// --

BOOL
DFU_Upload( struct DFUTarget *target, const char *path )
{
	U8 *buffer;
	BPTR output;
	U16 block;
	S32 length;
	BOOL result;
	BOOL uploading;

	if ( ! ( target->Attributes & DFU_CAN_UPLOAD ) )
	{
		FPrintf( ErrorOutput(), "This DFU target does not advertise firmware upload.\n" );

		return ( FALSE );
	}

	if ( ! DFU_Ready( target ) )
	{
		return ( FALSE );
	}

	buffer = AllocVecTags( target->TransferSize, TAG_END );

	if ( ! buffer )
	{
		return ( FALSE );
	}

	result = FALSE;
	uploading = FALSE;
	block = 0;

	output = Open( path, MODE_READWRITE );

	if ( ! output )
	{
		FPrintf( ErrorOutput(), "Could not open the output file.\n" );

		goto bailout;
	}

	if ( GetFileSize( output ) != 0 )
	{
		FPrintf( ErrorOutput(), "Choose an empty or new output file.\n" );

		goto bailout;
	}

	for( ;; )
	{
		if ( CheckSignal( SIGBREAKF_CTRL_C ) )
		{
			break;
		}

		length = DFU_Control( target, TRUE, DFU_UPLOAD, block, buffer, target->TransferSize, TRUE );

		if ( length < 0 )
		{
			break;
		}

		uploading = ( length == target->TransferSize );

		if ( ( length ) && ( Write( output, buffer, length ) != length ) )
		{
			FPrintf( ErrorOutput(), "Could not write the uploaded firmware.\n" );
			break;
		}

		if ( length < target->TransferSize )
		{
			result = TRUE;
			break;
		}

		block++;
	}

	if ( ( ! result ) && ( uploading ) )
	{
		DFU_Control( target, FALSE, DFU_ABORT, 0, NULL, 0, FALSE );
	}

bailout:
	if ( ( output ) && ( ! Close( output ) ) )
	{
		result = FALSE;
	}

	FreeVec( buffer );

	return ( result );
}

// --
