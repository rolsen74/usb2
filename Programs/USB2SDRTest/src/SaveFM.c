
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include <proto/dos.h>
#include <proto/exec.h>
#include "SDRTest.h"
#include "../../../Drivers/Audio/Common/Wav.h"
#include "../../../Drivers/SDR/src/OutputFile.h"

// --

S32
SDR_WriteFM( const char *path, const U8 *iq, BPTR input, U64 bytes, U32 sampleRate )
{
	struct SDRFMDecoder *decoder;

	U8 header[AUDIO_WAV_MAX_HEADER_SIZE];
	U8 *buffer;
	U8 *pcm;
	const char *failure;
	U64 pairs;
	U64 multiplexSamples;
	U32 multiplexRate;
	U32 block;
	U32 frames;
	U32 processed;
	U32 headerBytes;
	BPTR file;
	S32 saved;

	pairs = bytes / 2;
	multiplexSamples = pairs / SDR_FM_DECIMATION;
	multiplexRate = sampleRate / SDR_FM_DECIMATION;

	if ( ( multiplexSamples > ( (U64)0x7fffffc0 * multiplexRate ) / SDR_FM_AUDIO_RATE ) ||
		 ( multiplexSamples * SDR_FM_AUDIO_RATE < multiplexRate ) )
	{
		Printf( "I/Q length is outside the range of a PCM WAV file.\n" );

		return ( FALSE );
	}

	processed = 0;
	saved = FALSE;
	file = 0;

	decoder = SDR_CreateFMDecoder( sampleRate, SDR_FM_AUDIO_RATE );

	frames = ( ( SDR_FM_BLOCK_PAIRS / SDR_FM_DECIMATION ) * SDR_FM_AUDIO_RATE + multiplexRate - 1 ) / multiplexRate;

	pcm = AllocVecTags( frames * 2, TAG_END );

	buffer = input ? AllocVecTags( SDR_FM_BLOCK_PAIRS * 2, TAG_END ) : NULL;

	if ( ( ! decoder ) || ( ! pcm ) || ( ( input ) && ( ! buffer ) ) )
	{
		Printf( "Could not allocate the FM decode buffers.\n" );

		goto bailout;
	}

	file = SDR_OpenOutput( path, &failure );

	if ( ! file )
	{
		Printf( "%s (%s)\n", failure, path );

		goto bailout;
	}

	headerBytes = Audio_Wav_Header( header, 0, SDR_FM_AUDIO_RATE, 1 );

	failure = SDR_AppendOutput( file, header, headerBytes, 0 );

	if ( failure )
	{
		Printf( "%s (%s)\n", failure, path );

		goto bailout;
	}

	while( pairs )
	{
		if ( CheckSignal( SIGBREAKF_CTRL_C ) )
		{
			Printf( "FM decoding interrupted.\n" );

			break;
		}

		block = MIN( pairs, SDR_FM_BLOCK_PAIRS );

		if ( input )
		{
			if ( Read( input, buffer, block * 2 ) != (S32) ( block * 2 ) )
			{
				Printf( "Could not read the next I/Q block.\n" );

				break;
			}

			iq = buffer;
		}

		if ( SDR_RepeatedIQ( iq, block * 2 ) )
		{
			Printf( "Repeated I/Q detected. FM decoding stopped.\n" );

			break;
		}

		frames = SDR_ProcessFM( decoder, iq, block, pcm );

		if ( frames )
		{
			failure = SDR_AppendOutput( file, pcm, frames * 2, headerBytes + (U64) processed * 2 );

			if ( failure )
			{
				Printf( "%s (%s)\n", failure, path );

				break;
			}
		}

		processed += frames;
		iq += block * 2;
		pairs -= block;
	}

	Audio_Wav_Header( header, processed * 2, SDR_FM_AUDIO_RATE, 1 );

	if ( ( ! ChangeFilePosition( file, 0, OFFSET_BEGINNING ) ) ||
		 ( Write( file, header, headerBytes ) != (S32) headerBytes ) )
	{
		goto write_error;
	}

	saved = ( ! pairs );
	goto bailout;

write_error:
	Printf( "Could not finalize the WAV header in %s. The captured PCM remains in the file.\n", path );

bailout:
	if ( ( file ) && ( ! Close( file ) ) )
	{
		PrintFault( IoErr(), path );

		saved = FALSE;
	}

	if ( saved )
	{
		Printf( "Saved %lu mono PCM16 frames at %lu Hz to %s.\n", processed, (U32) SDR_FM_AUDIO_RATE, path );
	}

	FreeVec( buffer );

	FreeVec( pcm );

	FreeVec( decoder );

	return ( saved );
}

// --
