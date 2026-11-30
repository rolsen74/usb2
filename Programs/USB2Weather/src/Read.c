
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Weather.h"

#include <proto/dos.h>
#include <proto/exec.h>
#include <string.h>

// --

#define WEATHER_READ_BLOCK 0xa1
#define WEATHER_SET_REPORT 0x09
#define WEATHER_OUTPUT_REPORT 0x0200
#define WEATHER_TIMEOUT 1500000U
#define WEATHER_DATA_START 0x0100U
#define WEATHER_TRIES 4

// --

U16
Weather_Word( const U8 *bytes )
{
	return ( (U16) bytes[0] | ( (U16) bytes[1] << 8 ) );
}

// --

static BOOL
Read_Block( struct WeatherDevice *device, U16 address, U8 *block )
{
	struct USB2_EPResource *control;
	struct USB2_SetupData *setup;
	struct USB2_IORequest *io;

	U8 command[8];
	U32 received;
	U32 size;
	S32 error;

	if ( CheckSignal( SIGBREAKF_CTRL_C ) )
	{
		return ( FALSE );
	}

	control = device->Reg->Res_Control;
	setup = control->SetupData;
	io = control->IORequests[0];

	command[0] = WEATHER_READ_BLOCK;
	command[1] = address >> 8;
	command[2] = address;
	command[3] = WEATHER_BLOCK_SIZE;
	command[4] = command[0];
	command[5] = command[1];
	command[6] = command[2];
	command[7] = command[3];

	setup->RequestType = REQTYPE_Write | REQTYPE_Class | REQTYPE_Interface;
	setup->RequestCode = WEATHER_SET_REPORT;
	setup->Value = LE_SWAP16( WEATHER_OUTPUT_REPORT );
	setup->Index = 0;
	setup->Length = LE_SWAP16( sizeof( command ) );
	io->io_SetupData = setup;
	io->io_SetupLength = sizeof( *setup );
	io->io_Command = CMD_WRITE;
	io->io_Data = command;
	io->io_Length = sizeof( command );
	io->io_Actual = 0;
	io->io_TimeOut = WEATHER_TIMEOUT;

	error = DoIO( (PTR) io );

	io->io_Data = NULL;
	io->io_Length = 0;

	if ( ( error ) || ( io->io_Actual != sizeof( command ) ) )
	{
		FPrintf( ErrorOutput(), "Weather read command failed at %04lx (%ld, %lu bytes).\n",
			(unsigned long) address, (long) error, (unsigned long) io->io_Actual );

		return ( FALSE );
	}

	io = device->In->IORequests[0];
	io->io_Command = CMD_READ;
	io->io_Data = device->In->Buffers[0];
	io->io_TimeOut = WEATHER_TIMEOUT;
	io->io_AllowShortPackets = TRUE;

	received = 0;

	while( received < WEATHER_BLOCK_SIZE )
	{
		if ( CheckSignal( SIGBREAKF_CTRL_C ) )
		{
			return ( FALSE );
		}

		// Some consoles return a block in several interrupt packets.
		size = WEATHER_BLOCK_SIZE - received;
		io->io_Length = size;
		io->io_Actual = 0;

		error = DoIO( (PTR) io );

		if ( ( error ) || ( ! io->io_Actual ) || ( io->io_Actual > size ) )
		{
			FPrintf( ErrorOutput(), "Weather reply failed at %04lx (%ld, %lu bytes).\n",
				(unsigned long) address, (long) error, (unsigned long) io->io_Actual );

			return ( FALSE );
		}

		memcpy( block + received, io->io_Data, io->io_Actual );

		received += io->io_Actual;
	}

	return ( TRUE );
}

// --

BOOL
Weather_Read( struct WeatherDevice *device, BOOL solar, U8 *record )
{
	U8 block[WEATHER_BLOCK_SIZE];
	U8 sample[WEATHER_SOLAR_SIZE];
	U32 iteration;
	U32 address;
	U32 previous;
	U32 relative;
	U32 base;
	U32 offset;
	U32 count;
	U32 length;

	length = solar ? WEATHER_SOLAR_SIZE : WEATHER_RECORD_SIZE;
	previous = 0;

	for( iteration = 0; iteration < WEATHER_TRIES; iteration++ )
	{
		if ( ! Read_Block( device, 0, block ) )
		{
			return ( FALSE );
		}

		address = Weather_Word( block + 30 );

		if ( ( ! block[16] ) || ( block[16] > 240 ) || ( address < WEATHER_DATA_START ) ||
			( address + length > 0x10000U ) )
		{
			previous = 0;
			continue;
		}

		relative = address - WEATHER_DATA_START;

		// Both console formats share the first 16 bytes of each reading.
		if ( ( relative % WEATHER_SOLAR_SIZE ) && ( ( solar ) || ( relative % WEATHER_RECORD_SIZE ) ) )
		{
			previous = 0;
			continue;
		}

		base = address & ~( WEATHER_BLOCK_SIZE - 1 );
		offset = address - base;
		count = WEATHER_BLOCK_SIZE - offset;
		count = ( count < length ) ? count : length;

		if ( ! Read_Block( device, base, block ) )
		{
			return ( FALSE );
		}

		memcpy( sample, block + offset, count );

		if ( count < length )
		{
			if ( ! Read_Block( device, base + WEATHER_BLOCK_SIZE, block ) )
			{
				return ( FALSE );
			}

			memcpy( sample + count, block, length - count );
		}

		// The console updates this record in place. Require two matching reads.
		if ( ( address == previous ) && ( ! memcmp( sample, record, length ) ) )
		{
			return ( TRUE );
		}

		memcpy( record, sample, length );

		previous = address;
	}

	FPrintf( ErrorOutput(), "No stable weather record. Check the console model and try again.\n" );

	return ( FALSE );
}

// --
