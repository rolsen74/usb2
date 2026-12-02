
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include <proto/exec.h>
#include <devices/usb2defaults.h>
#include <dos/dos.h>
#include "USB2AHI.h"

// --

struct AudioEndpoint *
AHI_EnumerateEndpoints( ULONG *count )
{
	struct IOStdReq *io;
	struct MsgPort *port;
	struct AudioEndpoint *entries;

	*count = 0;

	port = AllocSysObjectTags( ASOT_PORT, TAG_END );

	if ( ! port )
	{
		return ( NULL );
	}

	entries = NULL;

	io = AllocSysObjectTags( ASOT_IOREQUEST, ASOIOR_Size, sizeof( *io ), ASOIOR_ReplyPort, port, TAG_END );

	if ( io )
	{
		if ( ! OpenDevice( AUDIO_DEVICE_NAME, USB2_MEDIA_QUERY_UNIT, (APTR) io, 0 ) )
		{
			entries = AllocVecTags( sizeof( *entries ) * AUDIO_ENDPOINT_CAPACITY, TAG_END );

			if ( entries )
			{
				io->io_Command = AUDIO_CMD_ENUM_ENDPOINTS;
				io->io_Offset = AUDIO_ENDPOINT_NATIVE_VERSION;
				io->io_Data = entries;
				io->io_Length = sizeof( *entries ) * AUDIO_ENDPOINT_CAPACITY;

				if ( DoIO( (APTR) io ) == IOERR_NOCMD )
				{
					io->io_Offset = AUDIO_ENDPOINT_VERSION;

					DoIO( (APTR) io );
				}

				if ( ( io->io_Error ) || ( io->io_Actual > io->io_Length ) ||
					( io->io_Actual % sizeof( *entries ) ) )
				{
					FreeVec( entries );

					entries = NULL;
				}
				else
				{
					*count = io->io_Actual / sizeof( *entries );
				}
			}

			CloseDevice( (APTR) io );
		}

		FreeSysObject( ASOT_IOREQUEST, io );
	}

	FreeSysObject( ASOT_PORT, port );

	return ( entries );
}

// --

enum AHIOutputSelection
AHI_OutputPreference( struct DOSIFace *dos, char *id )
{
	struct USB2Prefs prefs;

	const char *source;
	LONG length;
	U32 index;

	source = id;

	if ( USB2_ReadPrefs( dos, & prefs ) )
	{
		source = prefs.Audio;

		for( length = 0; source[length]; length++ )
		{
		}
	}
	else
	{
		length = USB2_GetEnv( dos, USB2_ENV( AUDIO_DEFAULT_VAR ), id, AUDIO_ENDPOINT_ID_SIZE, GVF_GLOBAL_ONLY );

		if ( length < 0 )
		{
			return ( ( dos->IoErr() == ERROR_OBJECT_NOT_FOUND ) ? AHI_OUTPUT_FIRST : AHI_OUTPUT_INVALID );
		}
	}

	if ( ( ! length ) || ( (ULONG) length >= AUDIO_ENDPOINT_ID_SIZE ) )
	{
		return ( AHI_OUTPUT_INVALID );
	}

	if ( source != id )
	{
		CopyMem( (APTR) source, id, length );
	}

	for( index = length; index < AUDIO_ENDPOINT_ID_SIZE; index++ )
	{
		id[index] = 0;
	}

	if ( AHI_SameID( id, USB2_PREF_AUTO ) )
	{
		return ( AHI_OUTPUT_FIRST );
	}

	if ( AHI_SameID( id, USB2_PREF_FIRST ) )
	{
		return ( AHI_OUTPUT_FIRST );
	}

	return ( AHI_OUTPUT_NAMED );
}

// --

BOOL
AHI_SameID( const char *left, const char *right )
{
	while( ( *left ) && ( *left == *right ) )
	{
		left++;
		right++;
	}

	return ( *left == *right );
}

// --

BOOL
AHI_CompatibleFormat( const struct AudioFormat *format )
{
	return ( ( AudioPCM_SampleBytes( format->Encoding ) ) && ( format->SampleRate ) &&
		( format->BitsPerSample == AudioPCM_ValidBits( format->Encoding ) ) &&
		( ( format->Channels == 1 ) || ( format->Channels == 2 ) ) );
}

// --

const struct AudioEndpoint *
AHI_SelectOutput( const struct AudioEndpoint *entries, ULONG count, enum AHIOutputSelection selection, const char *id, ULONG bits )
{
	const struct AudioEndpoint *endpoint;

	ULONG index;
	U32 formats;
	U32 required;

	required = AUDIO_ENDPOINT_ENCODING_BIT( AUDIO_ENCODING_PCM_S16LE );

	if ( bits == 8 )
	{
		required = AUDIO_ENDPOINT_ENCODING_BIT( AUDIO_ENCODING_PCM_S8 ) |
			AUDIO_ENDPOINT_ENCODING_BIT( AUDIO_ENCODING_PCM_U8 );
	}
	else if ( bits == 24 )
	{
		required = AUDIO_ENDPOINT_ENCODING_BIT( AUDIO_ENCODING_PCM_S24LE ) |
			AUDIO_ENDPOINT_ENCODING_BIT( AUDIO_ENCODING_PCM_S24_IN_32LE );
	}
	else if ( bits == 32 )
	{
		required = AUDIO_ENDPOINT_ENCODING_BIT( AUDIO_ENCODING_PCM_S32LE );
	}

	if ( ( selection == AHI_OUTPUT_AUTO ) && ( bits == 16 ) )
	{
		for ( index = 0; index < count; index++ )
		{
			endpoint = &entries[index];

			if ( ( endpoint->Transport == AUDIO_TRANSPORT_BLUETOOTH ) &&
				( ! ( endpoint->Flags & AUDIO_ENDPOINT_BUSY ) ) )
			{
				return ( endpoint );
			}
		}
	}

	for( index = 0; index < count; index++ )
	{
		endpoint = & entries[index];

		if ( ( endpoint->Direction != AUDIO_ENDPOINT_OUTPUT ) || ( ! AHI_CompatibleFormat( & endpoint->DefaultFormat ) ) )
		{
			continue;
		}

		formats = endpoint->Flags | AUDIO_ENDPOINT_ENCODING_BIT( endpoint->DefaultFormat.Encoding );

		if ( ! ( formats & required ) )
		{
			continue;
		}

		if ( ( selection == AHI_OUTPUT_FIRST ) ||
			( ( selection == AHI_OUTPUT_AUTO ) && ( ! ( endpoint->Flags & AUDIO_ENDPOINT_BUSY ) ) ) ||
			( ( selection == AHI_OUTPUT_NAMED ) && ( AHI_SameID( endpoint->ID, id ) ) ) )
		{
			return ( endpoint );
		}
	}

	return ( NULL );
}

// --

BOOL
AHI_EndpointSupportsRate( const struct AudioEndpoint *endpoint, ULONG rate )
{
	ULONG index;

	if ( rate == endpoint->DefaultFormat.SampleRate )
	{
		return ( TRUE );
	}

	if ( ! endpoint->RateCount )
	{
		return ( ( rate ) && ( rate >= endpoint->MinimumRate ) && ( rate <= endpoint->MaximumRate ) );
	}

	for( index = 0; index < MIN( endpoint->RateCount, AUDIO_ENDPOINT_MAX_RATES ); index++ )
	{
		if ( rate == endpoint->Rates[index] )
		{
			return ( TRUE );
		}
	}

	return ( FALSE );
}

// --

static void
AddRate( struct AHIRates *rates, ULONG rate )
{
	ULONG index;
	ULONG slot;

	if ( ( ! rate ) || ( rates->Count == sizeof( rates->Values ) / sizeof( rates->Values[0] ) ) )
	{
		return;
	}

	for( index = 0; ( index < rates->Count ) && ( rates->Values[index] < rate ); index++ )
	{
	}

	if ( ( index < rates->Count ) && ( rates->Values[index] == rate ) )
	{
		return;
	}

	for( slot = rates->Count; slot > index; slot-- )
	{
		rates->Values[slot] = rates->Values[slot - 1];
	}

	rates->Values[index] = rate;
	rates->Count++;
}

// --

void
AHI_GetRates( struct AHIRates *rates, const struct AudioEndpoint *endpoint, ULONG rate )
{
	static const ULONG common[] = { 8000, 11025, 16000, 22050, 24000, 32000, 44100, 48000, 88200, 96000,
		176400, 192000, 352800, 384000 };

	ULONG index;

	rates->Count = 0;

	AddRate( rates, rate );

	if ( ! endpoint )
	{
		return;
	}

	if ( endpoint->RateCount )
	{
		for( index = 0; index < MIN( endpoint->RateCount, AUDIO_ENDPOINT_MAX_RATES ); index++ )
		{
			AddRate( rates, endpoint->Rates[index] );
		}
	}
	else
	{
		if ( ( ! endpoint->MinimumRate ) || ( endpoint->MinimumRate > endpoint->MaximumRate ) )
		{
			return;
		}

		AddRate( rates, endpoint->MinimumRate );

		for( index = 0; index < sizeof( common ) / sizeof( common[0] ); index++ )
		{
			if ( AHI_EndpointSupportsRate( endpoint, common[index] ) )
			{
				AddRate( rates, common[index] );
			}
		}

		AddRate( rates, endpoint->MaximumRate );
	}
}

// --

BOOL
AHI_SetUSBRate( struct IOStdReq *io, ULONG sampleRate )
{
	U32 rate;

	rate = sampleRate;
	io->io_Command = AUDIO_CMD_SET_RATE;
	io->io_Data = & rate;
	io->io_Length = sizeof( rate );

	return ( ( ! DoIO( (APTR) io ) ) && ( io->io_Actual == sizeof( rate ) ) );
}

// --

BOOL
AHI_SetUSBEncoding( struct IOStdReq *io, U32 encoding, U32 rate )
{
	io->io_Command = AUDIO_CMD_SET_ENCODING;
	io->io_Data = & encoding;
	io->io_Length = sizeof( encoding );
	io->io_Offset = rate;

	if ( ( DoIO( (APTR) io ) ) || ( io->io_Actual != sizeof( encoding ) ) )
	{
		DebugPrintF( "USB2 AHI: USB encoding %lu at preferred %lu Hz rejected (error %ld).\n",
			encoding, rate, (LONG) io->io_Error );

		return ( FALSE );
	}

	return ( TRUE );
}

// --

void
AHI_GetInputRates( struct AHIRates *rates, const struct AudioEndpoint *entries, ULONG count )
{
	struct AHIRates input;

	ULONG index;
	ULONG item;

	rates->Count = 0;

	for( index = 0; index < count; index++ )
	{
		AddRate( rates, entries[index].DefaultFormat.SampleRate );
	}

	for( index = 0; index < count; index++ )
	{
		AHI_GetRates( & input, & entries[index], entries[index].DefaultFormat.SampleRate );

		for( item = 0; item < input.Count; item++ )
		{
			AddRate( rates, input.Values[item] );
		}
	}
}

// --
