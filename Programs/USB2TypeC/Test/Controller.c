
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "../src/TypeC.h"

// --

struct Controller
{
	U32 CCI;
	U32 Completion;
	U8 Data[16];
	U32 DataLength;
	U32 Delays;
	U32 Written;
	U32 Changes;
	U32 Interrupt;
	U32 Role;
	U32 CAM;
	U32 BadReply;
	U32 Hold;
	U32 Reject;
	U32 Unsupported;
	U32 Started;
	U8 CableLength;
	U8 CableFlags;
};

// --

static S32
Read( void *context, U16 reg, U8 *bytes, U32 size )
{
	struct Controller *chip;

	U32 index;

	chip = context;

	switch( reg )
	{
		case 0xf000:
			assert( size == 2 );
			bytes[0] = 0x20;
			bytes[1] = 1;
			break;

		case 0x0006:
			assert( size == 1 );
			bytes[0] = chip->Interrupt;
			break;

		case 0xf004:
			assert( size == 4 );

			for( index = 0; index < size; index++ )
			{
				bytes[index] = chip->CCI >> ( index * 8 );
			}
			break;

		case 0xf010:
			assert( ( chip->Interrupt & 0x80 ) && ( size == chip->DataLength ) );

			memcpy( bytes, chip->Data, size );
			break;

		default:
			assert( 0 );
	}

	return ( 1 );
}

// --

static S32
Write( void *context, U16 reg, U8 *bytes, U32 size )
{
	struct Controller *chip;

	chip = context;

	if ( reg == 0x0039 )
	{
		assert( size == 1 && ( bytes[0] == 1 || bytes[0] == 2 ) );
		chip->Started = bytes[0] == 1;
		chip->Interrupt = 1;

		return ( 1 );
	}

	if ( reg == 0x0006 )
	{
		assert( size == 1 && ( bytes[0] == 1 || bytes[0] == 0x80 ) );
		chip->Interrupt &= ~bytes[0];

		return ( 1 );
	}

	assert( reg == 0xf008 && size == 8 && !chip->Interrupt && chip->Started );
	chip->Written++;
	chip->DataLength = 0;
	chip->Completion = 0;

	memset( chip->Data, 0, sizeof( chip->Data ) );

	switch( bytes[0] )
	{
		case 1:
			chip->CCI = 0x08000000;
			return ( 1 );

		case 4:
			assert( bytes[2] == 2 && ( chip->CCI & 0x80000000 ) );
			chip->CCI = 0x20000000;
			chip->Interrupt = 0x80;
			return ( 1 );

		case 5:
			assert( bytes[2] == 1 );
			break;

		case 6:
			chip->DataLength = 16;
			chip->Data[4] = 1;
			chip->Data[5] = 60;
			chip->Data[8] = 1;
			break;

		case 0x11:
			assert( ! bytes[1] && bytes[2] == 1 && ! bytes[3] && ! bytes[4] &&
				! bytes[5] && ! bytes[6] && ! bytes[7] );

			chip->DataLength = chip->CableLength;
			chip->Data[0] = 0xa2;
			chip->Data[1] = 7; // 488 Mbit/s
			chip->Data[2] = 100;
			chip->Data[3] = chip->CableFlags;
			chip->Data[4] = 0xf3;
			break;

		case 0x12:
			assert( bytes[2] == 1 );
			chip->DataLength = 8;
			chip->Data[2] = 11 | ( chip->Role << 4 );
			chip->Data[4] = 0x78;
			chip->Data[5] = 0x56;
			chip->Data[6] = 0x34;
			chip->Data[7] = 0x12;
			break;

		case 0x0b:
			assert( bytes[2] == 0x81 && bytes[3] == 2 );
			chip->Role = 1;
			chip->Changes++;
			break;

		case 0x0c:
			assert( bytes[3] == 1 && bytes[4] == 0 );
			chip->DataLength = 6;
			chip->Data[0] = 1;
			chip->Data[1] = 0xff;
			chip->Data[2] = bytes[2] ? 0x41 : 0x42;
			chip->Data[bytes[2] ? 4 : 3] = 4;
			break;

		case 0x0d:
			chip->DataLength = 1;
			chip->Data[0] = 1;
			break;

		case 0x0e:
			chip->DataLength = 1;
			chip->Data[0] = chip->CAM;
			break;

		case 0x0f:
			assert( bytes[3] == 0 );
			assert( bytes[2] == 0x81 ? bytes[4] == 4 : bytes[2] == 1 && bytes[4] == 0 );
			chip->CAM = bytes[2] & 0x80 ? 0 : 0xff;
			chip->Changes++;
			break;

		default:
			assert( 0 );
	}

	chip->Completion = 0x80000000U | ( chip->DataLength << 8 );

	if ( chip->BadReply )
	{
		chip->Completion = 0x80001100U;
	}

	if ( chip->Reject )
	{
		chip->Completion = 0xc0000000U;
	}

	if ( chip->Unsupported )
	{
		chip->Completion = 0x82000000U;
	}

	chip->CCI = 0x10000000U;
	chip->Interrupt = 0x80;

	return ( 1 );
}

// --

static void
Advance( void *context )
{
	struct Controller *chip;

	chip = context;
	chip->Delays++;

	if ( ( ! chip->Interrupt ) && ( chip->Completion ) && ( ! chip->Hold ) )
	{
		chip->CCI = chip->Completion;
		chip->Completion = 0;
		chip->Interrupt = 0x80;
	}
}

// --

int
main( void )
{
	struct Controller chip = { .CAM = 0xff, .CableLength = 5, .CableFlags = 0x37 };
	struct UCSI ucsi = { .Context = &chip, .Read = Read, .Write = Write, .Delay = Advance };
	struct UCSICable cable;

	U32 rdo;
	U32 status;
	U32 writes;

	assert( CCG_Start( &ucsi ) == UCSI_OK );
	assert( UCSI_Start( &ucsi, 1 ) == UCSI_OK );
	assert( ucsi.Connectors == 1 && ucsi.Features == 60 );

	assert( UCSI_Status( &ucsi, 1, &status, &rdo ) == UCSI_OK );
	assert( status == 11 && rdo == 0x12345678 );
	assert( UCSI_Role( &ucsi, 1, 1 ) == UCSI_OK );
	assert( UCSI_Role( &ucsi, 1, 1 ) == UCSI_OK && chip.Changes == 1 );

	writes = chip.Written;
	assert( UCSI_DisplayPort( &ucsi, 2, 0, 4 ) == UCSI_UNAVAILABLE && chip.Written == writes );
	assert( UCSI_DisplayPort( &ucsi, 1, 0, 8 ) == UCSI_UNAVAILABLE && chip.Changes == 1 );
	assert( UCSI_DisplayPort( &ucsi, 1, 0, 4 ) == UCSI_OK && chip.CAM == 0 );
	assert( UCSI_DisplayPort( &ucsi, 1, 0, 0 ) == UCSI_OK && chip.CAM == 0xff );

	writes = chip.Written;

	assert( UCSI_Cable( &ucsi, 0, &cable ) == UCSI_UNAVAILABLE && chip.Written == writes );

	assert( UCSI_Cable( &ucsi, 2, &cable ) == UCSI_UNAVAILABLE && chip.Written == writes );

	ucsi.Features &= ~( 1U << 5 );

	assert( UCSI_Cable( &ucsi, 1, &cable ) == UCSI_UNSUPPORTED && chip.Written == writes );

	ucsi.Features |= 1U << 5;

	assert( UCSI_Cable( &ucsi, 1, &cable ) == UCSI_OK && chip.Written == writes + 2 );

	assert( cable.Speed == 488 && cable.SpeedUnit == 2 && cable.CurrentMa == 5000 );

	assert( cable.Plug == 2 && cable.VBUS && cable.Active && cable.ConfigurableDirection );

	assert( cable.AltModes && cable.Latency == 3 && chip.Changes == 3 );

	chip.CableFlags = 0x28;

	assert( UCSI_Cable( &ucsi, 1, &cable ) == UCSI_OK );

	assert( cable.Plug == 1 && ! cable.VBUS && ! cable.Active && ! cable.ConfigurableDirection && ! cable.AltModes );

	chip.CableFlags = 0x37;
	chip.CableLength = 4;

	assert( UCSI_Cable( &ucsi, 1, &cable ) == UCSI_PROTOCOL && cable.Plug == 1 );

	chip.CableLength = 6;

	assert( UCSI_Cable( &ucsi, 1, &cable ) == UCSI_PROTOCOL && cable.Plug == 1 );

	chip.CableLength = 5;
	chip.Reject = 1;

	assert( UCSI_Cable( &ucsi, 1, &cable ) == UCSI_REJECTED && cable.Plug == 1 );

	chip.Reject = 0;
	chip.Unsupported = 1;

	assert( UCSI_Cable( &ucsi, 1, &cable ) == UCSI_UNSUPPORTED && cable.Plug == 1 );

	chip.Unsupported = 0;

	chip.BadReply = 1;
	assert( UCSI_Command( &ucsi, 6 ) == UCSI_PROTOCOL && ucsi.Length == 0 );
	chip.Reject = 1;
	assert( UCSI_Command( &ucsi, 6 ) == UCSI_REJECTED );
	chip.Unsupported = 1;
	assert( UCSI_Command( &ucsi, 6 ) == UCSI_UNSUPPORTED );
	chip.Hold = 1;
	assert( UCSI_Command( &ucsi, 6 ) == UCSI_TIMEOUT );

	puts( "CCG and UCSI command, cable properties, PD role swap, and DisplayPort mode tests passed." );

	return ( 0 );
}

// --
