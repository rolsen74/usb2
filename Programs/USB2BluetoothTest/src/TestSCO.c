
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include <proto/dos.h>
#include <proto/exec.h>
#include <interfaces/bluetooth2sco.h>
#include "BluetoothTest.h"

// --

struct SCOTest
{
	struct BTSCOLink Link;

	const struct BTSCOWire *Wire;
	ULONG Intervals;
	ULONG Bytes;
	ULONG Packets;
	ULONG Lost;
	ULONG Empty;
	ULONG Payload;
	UBYTE Header[3];
	UBYTE HeaderUsed;
	UBYTE PacketStatus;
	UBYTE Disconnected;
};

// --

static int32_t
SendSilence( void *context, uint8_t *slots, uint16_t *lengths, uint32_t count, uint16_t stride )
{
	struct SCOTest *test;

	uint8_t *slot;
	ULONG alignment;
	ULONG index;
	ULONG byte;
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

		for ( byte = 0; byte < lengths[index]; byte++ )
		{
			slot[byte] = 0;
		}

		if ( ! ( index % alignment ) )
		{
			slot[0] = test->Link.Handle;
			slot[1] = test->Link.Handle >> 8;
			slot[2] = 16 * alignment;
		}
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

			offset += pending;
			test->Payload -= pending;

			if ( ! test->Payload )
			{
				if ( ! test->PacketStatus )
				{
					test->Packets++;
					test->Bytes += test->Header[2];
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
CountPackets( void *context, const struct BTSCOLink *link, const struct BTSCOWire *wire, struct BTHCIError *error )
{
	struct BTSCOStream stream;
	struct SCOTest *test;

	test = context;
	test->Link = *link;
	test->Wire = wire;

	if ( ( ! wire->Stream ) || ( ! wire->PollEvent ) )
	{
		return ( BT_HCI_UNSUPPORTED );
	}

	stream.BatchAlignment = wire->OutStride >= 19 ? 1 : ( wire->OutStride == 18 ? 2 : 3 );

	if ( link->TxPayloadMax < 16 * stream.BatchAlignment )
	{
		return ( BT_HCI_UNSUPPORTED );
	}

	stream.Context = test;
	stream.Intervals = test->Intervals - test->Intervals % stream.BatchAlignment;
	stream.Produce = SendSilence;
	stream.Consume = ReadPackets;

	error->TransportError = wire->Stream( wire->HCI.Context, &stream );

	test->Wire = NULL;

	return ( error->TransportError ? BT_SCO_TRANSFER_ERROR : BT_HCI_OK );
}

// --

LONG
TestSCO( struct IORequest *io, ULONG unit, const char *address, LONG seconds )
{
	struct Bluetooth2SCOIFace *sco;
	struct BTSCOSession session;
	struct SCOTest test;
	struct BTHCIError error;
	enum BTHCIResult result;

	test = (struct SCOTest) { 0 };
	session = (struct BTSCOSession) { 0 };

	if ( ( seconds < 1 ) || ( seconds > 60 ) || ( ! ParseAddress( address, session.Address ) ) )
	{
		Printf( "Supply a Bluetooth address and a duration from 1 to 60 seconds.\n" );

		return ( RETURN_FAIL );
	}

	sco = (APTR) GetInterface( (APTR) io->io_Device, BLUETOOTH2_SCO_INTERFACE, BLUETOOTH2_SCO_VERSION, NULL );

	if ( ! sco )
	{
		Printf( "The loaded bluetooth2.device does not expose the SCO interface.\n" );

		return ( RETURN_FAIL );
	}

	test.Intervals = seconds * 1000;
	session.Context = &test;
	session.Exchange = CountPackets;
	session.MinimumBytesPerInterval = 17;
	session.TxBandwidth = 8000;
	session.RxBandwidth = 8000;
	session.MaxLatency = 0xffff;
	session.VoiceSetting = 0x0060;
	session.RetransmissionEffort = 0xff;
	session.PacketTypes = 0x03ff;

	result = sco->Connect( unit, &session, &error );

	DropInterface( (APTR) sco );

	if ( result == BT_HCI_OK )
	{
		Printf( "Synchronous handle $%03lx, %lu HCI packets (%lu payload bytes), %lu lost and %lu empty USB intervals.\n",
			(ULONG) test.Link.Handle, test.Packets, test.Bytes, test.Lost, test.Empty );

		return ( test.Bytes ? RETURN_OK : RETURN_WARN );
	}

	if ( result == BT_HCI_NO_SAVED_KEY )
	{
		Printf( "Pair and save a bond with the peer before testing SCO.\n" );
	}
	else if ( result == BT_HCI_UNSUPPORTED )
	{
		Printf( "The selected controller has no usable SCO transport or matching PCM packet capacity.\n" );
	}
	else if ( result == BT_SCO_CANCELLED )
	{
		Printf( "SCO test cancelled.\n" );
	}
	else if ( result == BT_SCO_RESTORE_ERROR )
	{
		Printf( "Could not return the SCO interface to idle. Reconnect the adapter.\n" );
	}
	else if ( test.Disconnected )
	{
		Printf( "The peer disconnected the SCO link.\n" );
	}
	else if ( result == BT_SCO_TRANSFER_ERROR )
	{
		Printf( "SCO isochronous transfer failed (USB error %ld).\n", (LONG) error.TransportError );
	}
	else
	{
		Printf( "SCO connection failed (result %lu).\n", (ULONG) result );

		ReportHCIError( result, &error );
	}

	return ( RETURN_FAIL );
}

// --
