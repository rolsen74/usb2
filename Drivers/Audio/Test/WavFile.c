
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include <proto/exec.h>
#include <proto/dos.h>
#include <devices/usb2.h>
#include "../Common/Wav.h"
#include "WavFile.h"

// --

S32
Audio_TestReadWav( BPTR file, U8 *data, U32 size )
{
	S32 actual;

	while( size )
	{
		actual = Read( file, data, size );

		if ( actual <= 0 )
		{
			return ( FALSE );
		}

		data += actual;
		size -= actual;
	}

	return ( TRUE );
}

// --

static S32
ReadFile( PTR context, U64 offset, U8 *data, U32 size )
{
	BPTR file;

	file = *(const BPTR *) context;

	if ( ! ChangeFilePosition( file, offset, OFFSET_BEGINNING ) )
	{
		return ( FALSE );
	}

	return ( Audio_TestReadWav( file, data, size ) );
}

// --

BPTR
Audio_TestOpenWav( const char *name, struct AudioWavLayout *wav )
{
	BPTR file;
	S64 size;

	file = Open( name, MODE_OLDFILE );

	if ( ! file )
	{
		Printf( "Could not open WAV %s.\n", name );

		return ( 0 );
	}

	size = GetFileSize( file );

	if ( ( size < 0 ) || ( ! Audio_Wav_ReadLayout( ReadFile, & file, size, wav ) ) ||
		( ! ChangeFilePosition( file, wav->Offset, OFFSET_BEGINNING ) ) )
	{
		Printf( "Could not read a mono, stereo, or four-channel PCM16 WAV from %s.\n", name );

		Close( file );

		return ( 0 );
	}

	return ( file );
}

// --

U8 *
Audio_TestLoadWav( const char *name, struct AudioWav *wav )
{
	BPTR file;
	S64 size;
	U8 *data;

	data = NULL;

	file = Open( name, MODE_OLDFILE );

	if ( ! file )
	{
		Printf( "Could not open WAV %s.\n", name );

		return ( NULL );
	}

	size = GetFileSize( file );

	if ( ( size < 12 ) || ( size > AUDIO_TEST_WAV_LIMIT ) )
	{
		Printf( "The WAV must be a readable file of up to 32 MiB.\n" );
		goto bailout;
	}

	data = AllocVecTags( (U32) size, TAG_END );

	if ( ! data )
	{
		Printf( "Could not allocate the WAV buffer.\n" );
		goto bailout;
	}

	if ( ( ! Audio_TestReadWav( file, data, size ) ) || ( ! Audio_Wav_Parse( data, (U32) size, wav ) ) )
	{
		Printf( "Could not read a mono, stereo, or four-channel PCM16 WAV from %s.\n", name );

		FreeVec( data );

		data = NULL;
	}

bailout:
	Close( file );

	return ( data );
}
