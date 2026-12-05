
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <interfaces/bluetooth2sco.h>
#include "BluetoothTest.h"

// --

#define SCO_AIR_CVSD 2

struct SCOTest
{
	struct BTSCOLink Link;

	const struct BTSCOWire *Wire;
	const UBYTE *Playback;
	UBYTE *Recording;
	ULONG PlaybackSize;
	ULONG Played;
	ULONG RecordingSize;
	ULONG Recorded;
	ULONG Intervals;
	ULONG Bytes;
	ULONG Packets;
	ULONG Lost;
	ULONG Empty;
	ULONG Payload;
	UBYTE Header[3];
	UBYTE Packet[255];
	UBYTE HeaderUsed;
	UBYTE PacketStatus;
	UBYTE Disconnected;
	UBYTE RequiredStride;
};

// --

static int32_t
SendPCM( void *context, uint8_t *slots, uint16_t *lengths, uint32_t count, uint16_t stride )
{
	struct SCOTest *test;

	uint8_t *slot;
	ULONG alignment;
	ULONG index;
	ULONG header;
	ULONG bytes;
	ULONG remainder;

	test = context;
	alignment = stride >= 19 ? 1 : ( stride == 18 ? 2 : 3 );

	if ( ( stride < 17 ) || ( count % alignment ) )
	{
		return ( IOERR_BADLENGTH );
	}

	remainder = 0;

	for ( index = 0; index < count; index++ )
	{
		slot = slots + index * stride;

		if ( ! ( index % alignment ) )
		{
			remainder = 3 + 16 * alignment;
		}

		lengths[index] = remainder < stride ? remainder : stride;
		remainder -= lengths[index];

		header = 0;

		if ( ! ( index % alignment ) )
		{
			slot[0] = test->Link.Handle;
			slot[1] = test->Link.Handle >> 8;
			slot[2] = 16 * alignment;
			header = 3;
		}

		bytes = lengths[index] - header;

		if ( bytes > test->PlaybackSize - test->Played )
		{
			bytes = test->PlaybackSize - test->Played;
		}

		if ( bytes )
		{
			memcpy( slot + header, test->Playback + test->Played, bytes );

			test->Played += bytes;
		}

		memset( slot + header + bytes, 0, lengths[index] - header - bytes );
	}

	return ( 0 );
}

// --

static int32_t
ReadPackets( void *context, const uint8_t *slots, const uint16_t *lengths, uint32_t count, uint16_t stride )
{
	struct SCOTest *test;

	const uint8_t *data;
	ULONG offset;
	ULONG index;
	ULONG pending;
	uint32_t eventLength;
	uint32_t handle;
	int32_t error;

	test = context;

	for ( index = 0; index < count; index++ )
	{
		if ( lengths[index] == BT_SCO_LOST_INTERVAL )
		{
			test->Lost++;
			test->HeaderUsed = 0;
			test->Payload = 0;

			continue;
		}

		if ( ! lengths[index] )
		{
			test->Empty++;

			continue;
		}

		data = slots + index * stride;
		offset = 0;

		while ( offset < lengths[index] )
		{
			if ( test->HeaderUsed < 3 )
			{
				test->Header[test->HeaderUsed++] = data[offset++];

				if ( test->HeaderUsed != 3 )
				{
					continue;
				}

				handle = test->Header[0] | ( (uint32_t) test->Header[1] << 8 );

				if ( ( handle & 0xc000 ) || ( ( handle & 0x0fff ) != test->Link.Handle ) || ( ! test->Header[2] ) )
				{
					test->HeaderUsed = 0;

					break;
				}

				test->Payload = test->Header[2];
				test->PacketStatus = ( handle >> 12 ) & 3;
			}

			pending = lengths[index] - offset;

			if ( pending > test->Payload )
			{
				pending = test->Payload;
			}

			if ( ( test->Recording ) && ( ! test->PacketStatus ) )
			{
				memcpy( test->Packet + test->Header[2] - test->Payload, data + offset, pending );
			}

			offset += pending;
			test->Payload -= pending;

			if ( ! test->Payload )
			{
				if ( ! test->PacketStatus )
				{
					test->Packets++;
					test->Bytes += test->Header[2];

					if ( ( test->Recording ) && ( ! ( test->Header[2] & 1 ) ) &&
						( test->Header[2] <= test->RecordingSize - test->Recorded ) )
					{
						memcpy( test->Recording + test->Recorded, test->Packet, test->Header[2] );

						test->Recorded += test->Header[2];
					}
				}

				test->HeaderUsed = 0;
			}
		}
	}

	for ( index = 0; index < 4; index++ )
	{
		error = test->Wire->PollEvent( test->Wire->HCI.Context, &data, &eventLength );

		if ( ( error ) || ( ! eventLength ) )
		{
			return ( error );
		}

		if ( ( eventLength == 6 ) && ( data[0] == 0x05 ) && ( ! data[2] ) &&
			( ( data[3] | ( (uint32_t) data[4] << 8 ) ) == test->Link.Handle ) )
		{
			test->Disconnected = TRUE;

			return ( IOERR_ABORTED );
		}
	}

	return ( 0 );
}

// --

static enum BTHCIResult
ExchangePCM( void *context, const struct BTSCOLink *link, const struct BTSCOWire *wire, struct BTHCIError *error )
{
	struct BTSCOStream stream;
	struct SCOTest *test;

	test = context;
	test->Link = *link;

	if ( ( ! wire->Stream ) || ( ! wire->PollEvent ) )
	{
		return ( BT_HCI_UNSUPPORTED );
	}

	stream.BatchAlignment = wire->OutStride >= 19 ? 1 : ( wire->OutStride == 18 ? 2 : 3 );

	if ( link->AirMode != SCO_AIR_CVSD )
	{
		return ( BT_HCI_UNSUPPORTED );
	}

	if ( link->TxPayloadMax < 16 * stream.BatchAlignment )
	{
		if ( link->TxPayloadMax >= 16 )
		{
			test->RequiredStride = link->TxPayloadMax >= 32 ? 18 : 19;
		}

		return ( BT_HCI_UNSUPPORTED );
	}

	test->Wire = wire;
	stream.Context = test;
	stream.Intervals = ( ( test->Intervals + stream.BatchAlignment - 1 ) / stream.BatchAlignment ) * stream.BatchAlignment;
	stream.Produce = SendPCM;
	stream.Consume = ReadPackets;

	error->TransportError = wire->Stream( wire->HCI.Context, &stream );

	test->Wire = NULL;

	return ( error->TransportError ? BT_SCO_TRANSFER_ERROR : BT_HCI_OK );
}

// --

static LONG
Connect( struct IORequest *io, ULONG unit, struct BTSCOSession *session, struct SCOTest *test )
{
	struct Bluetooth2SCOIFace *sco;
	struct BTHCIError error;
	enum BTHCIResult result;

	sco = (APTR) GetInterface( (APTR) io->io_Device, BLUETOOTH2_SCO_INTERFACE, BLUETOOTH2_SCO_VERSION, NULL );

	if ( ! sco )
	{
		Printf( "The loaded bluetooth2.device does not expose the SCO interface.\n" );

		return ( RETURN_FAIL );
	}

	session->Context = test;
	session->Exchange = ExchangePCM;
	session->MinimumBytesPerInterval = 17;
	session->TxBandwidth = 8000;
	session->RxBandwidth = 8000;
	session->MaxLatency = 0xffff;
	session->VoiceSetting = 0x0060;
	session->RetransmissionEffort = 0xff;
	session->PacketTypes = 0x03ff;

	result = sco->Connect( unit, session, &error );

	if ( ( result == BT_HCI_UNSUPPORTED ) && ( test->RequiredStride > session->MinimumBytesPerInterval ) )
	{
		session->MinimumBytesPerInterval = test->RequiredStride;

		result = sco->Connect( unit, session, &error );
	}

	DropInterface( (APTR) sco );

	if ( result == BT_HCI_OK )
	{
		Printf( "Synchronous handle $%03lx, %lu HCI packets (%lu payload bytes), %lu lost and %lu empty USB intervals.\n",
			(ULONG) test->Link.Handle, test->Packets, test->Bytes, test->Lost, test->Empty );

		return ( test->Bytes ? RETURN_OK : RETURN_WARN );
	}

	if ( result == BT_HCI_NO_SAVED_KEY )
	{
		Printf( "Pair and save a bond with the peer before testing SCO.\n" );
	}
	else if ( result == BT_HCI_UNSUPPORTED )
	{
		Printf( "The controller or link did not provide compatible CVSD transport and PCM packet capacity.\n" );
	}
	else if ( result == BT_SCO_CANCELLED )
	{
		Printf( "SCO test cancelled.\n" );
	}
	else if ( result == BT_SCO_RESTORE_ERROR )
	{
		Printf( "Could not return the SCO interface to idle. Reconnect the adapter.\n" );
	}
	else if ( ( test->Disconnected ) && ( result == BT_SCO_TRANSFER_ERROR ) )
	{
		Printf( "The peer disconnected the SCO link.\n" );
	}
	else if ( result == BT_SCO_TRANSFER_ERROR )
	{
		Printf( "SCO transport failed (USB error %ld).\n", (LONG) error.TransportError );
	}
	else
	{
		Printf( "SCO connection failed (result %lu).\n", (ULONG) result );

		ReportHCIError( result, &error );
	}

	return ( RETURN_FAIL );
}

// --

LONG
TestSCO( struct IORequest *io, ULONG unit, const char *address, LONG seconds, const char *input, const char *output )
{
	struct BTSCOSession session;
	struct SCOTest test;
	FILE *file;

	UBYTE *playback;
	ULONG capacity;
	LONG result;
	LONG failed;

	test = (struct SCOTest) { 0 };
	session = (struct BTSCOSession) { 0 };
	playback = NULL;
	result = RETURN_FAIL;

	if ( ( seconds < 1 ) || ( seconds > 60 ) || ( ! ParseAddress( address, session.Address ) ) )
	{
		Printf( "Supply a Bluetooth address and a duration from 1 to 60 seconds.\n" );

		return ( result );
	}

	test.Intervals = seconds * 1000;
	capacity = test.Intervals * 16;

	if ( input )
	{
		playback = malloc( capacity );

		if ( ! playback )
		{
			goto bailout;
		}

		file = fopen( input, "rb" );

		if ( ! file )
		{
			perror( input );

			goto bailout;
		}

		test.PlaybackSize = fread( playback, 1, capacity, file );
		test.Playback = playback;

		failed = ( fgetc( file ) != EOF ) || ( ferror( file ) ) || ( test.PlaybackSize & 1 );

		fclose( file );

		if ( failed )
		{
			Printf( "Expected complete 16-bit PCM samples within the selected duration.\n" );

			goto bailout;
		}
	}

	if ( output )
	{
		// Complete the last packet group, which can add at most two USB intervals.
		test.RecordingSize = capacity + 32;

		test.Recording = malloc( test.RecordingSize );

		if ( ! test.Recording )
		{
			goto bailout;
		}
	}

	result = Connect( io, unit, &session, &test );

	if ( ( output ) && ( result == RETURN_OK ) )
	{
		if ( ! test.Recorded )
		{
			Printf( "No complete PCM samples were captured.\n" );

			result = RETURN_WARN;

			goto bailout;
		}

		file = fopen( output, "wb" );

		if ( ! file )
		{
			perror( output );

			result = RETURN_FAIL;

			goto bailout;
		}

		failed = fwrite( test.Recording, 1, test.Recorded, file ) != test.Recorded;

		if ( ( fclose( file ) ) || ( failed ) )
		{
			Printf( "Could not save the complete SCO recording.\n" );

			result = RETURN_FAIL;
		}
		else
		{
			Printf( "Saved %lu bytes of SCO PCM.\n", test.Recorded );
		}
	}

bailout:
	free( test.Recording );

	free( playback );

	return ( result );
}

// --
