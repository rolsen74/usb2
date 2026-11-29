
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include <proto/dos.h>
#include "SDRTest.h"
#include "../../../Drivers/SDR/src/OutputFile.h"

// --

struct Recording
{
	const char *Path;
	BPTR File;
	U64 Written;
};

// --

static S32
WriteIQ( PTR context, const U8 *samples, U32 bytes )
{
	struct Recording *recording;

	const char *failure;

	recording = context;

	if ( ! recording->File )
	{
		recording->File = SDR_OpenOutput( recording->Path, &failure );

		if ( ! recording->File )
		{
			Printf( "%s (%s)\n", failure, recording->Path );

			return ( FALSE );
		}
	}

	failure = SDR_AppendOutput( recording->File, samples, bytes, recording->Written );

	if ( failure )
	{
		Printf( "%s (%s)\n", failure, recording->Path );

		return ( FALSE );
	}

	recording->Written += bytes;

	return ( TRUE );
}

// --

S32
SDR_RecordIQ( struct USB2_Register *reg, U8 endpoint, const struct SDRTuning *tuning, const char *path, U64 bytes )
{
	struct Recording recording;

	S32 result;

	recording.Path = path;
	recording.File = 0;
	recording.Written = 0;

	Printf( "Recording I/Q at %lu Hz, %lu samples/s to %s. Ctrl+C stops.\n",
		tuning->Frequency, tuning->SampleRate, path );

	result = SDR_StreamIQ( reg, endpoint, tuning, bytes, WriteIQ, & recording );

	if ( recording.File )
	{
		if ( ! Close( recording.File ) )
		{
			PrintFault( IoErr(), path );

			result = RETURN_FAIL;
		}

		Printf( "Recorded %llu complete bytes to %s.\n", (unsigned long long) recording.Written, path );
	}

	return ( result );
}

// --
