
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Weather.h"

#include <stdio.h>

// --

#define WEATHER_MISSING (-32768)

// --

static S32
Temperature( const U8 *data )
{
	U16 value;

	value = Weather_Word( data );

	if ( value == 0xffff )
	{
		return ( WEATHER_MISSING );
	}

	return ( ( value & 0x8000 ) ? -(S32) ( value & 0x7fff ) : (S32) value );
}

// --

static void
Print_Value( const char *name, S32 value, const char *unit, BOOL tenths )
{
	U32 magnitude;

	if ( value == WEATHER_MISSING )
	{
		printf( "%-20s unavailable\n", name );
	}
	else if ( tenths )
	{
		magnitude = ( value < 0 ) ? -value : value;

		printf( "%-20s %s%lu.%lu %s\n", name, ( value < 0 ) ? "-" : "",
			(unsigned long) ( magnitude / 10 ), (unsigned long) ( magnitude % 10 ), unit );
	}
	else
	{
		printf( "%-20s %ld %s\n", name, (long) value, unit );
	}
}

// --

void
Weather_Print( const U8 *data, BOOL solar )
{
	U32 pressure;
	U32 wind;
	U32 gust;
	U32 rain;
	U32 light;
	U8 status;
	BOOL outdoor;

	pressure = Weather_Word( data + 7 );
	rain = Weather_Word( data + 13 );
	wind = data[9] | ( (U32) ( data[11] & 15 ) << 8 );
	gust = data[10] | ( (U32) ( data[11] >> 4 ) << 8 );
	status = data[15];
	outdoor = ( status == 0xff ) || ( ! ( status & 0x40 ) );

	printf( "Fine Offset weather station 1941:8021\n" );

	Print_Value( "Indoor temperature", Temperature( data + 2 ), "C", TRUE );

	Print_Value( "Indoor humidity", data[1] <= 100 ? data[1] : WEATHER_MISSING, "%", FALSE );

	Print_Value( "Outdoor temperature", outdoor ? Temperature( data + 5 ) : WEATHER_MISSING, "C", TRUE );

	Print_Value( "Outdoor humidity", ( ( outdoor ) && ( data[4] <= 100 ) ) ? data[4] : WEATHER_MISSING, "%", FALSE );

	Print_Value( "Absolute pressure", pressure == 0xffff ? WEATHER_MISSING : (S32) pressure, "hPa", TRUE );

	Print_Value( "Wind average", ( ( outdoor ) && ( data[9] != 0xff ) ) ? (S32) wind : WEATHER_MISSING, "m/s", TRUE );

	Print_Value( "Wind gust", ( ( outdoor ) && ( data[10] != 0xff ) ) ? (S32) gust : WEATHER_MISSING, "m/s", TRUE );

	Print_Value( "Wind direction", ( ( outdoor ) && ( data[12] < 16 ) ) ? data[12] * 225 : WEATHER_MISSING, "deg", TRUE );

	Print_Value( "Rain counter", rain == 0xffff ? WEATHER_MISSING : (S32) ( rain * 3 ), "mm", TRUE );

	if ( solar )
	{
		light = data[16] | ( (U32) data[17] << 8 ) | ( (U32) data[18] << 16 );

		Print_Value( "Illuminance", light == 0xffffff ? WEATHER_MISSING : (S32) light, "lux", TRUE );

		Print_Value( "UV index", data[19] == 0xff ? WEATHER_MISSING : data[19], "", FALSE );
	}

	if ( status != 0xff )
	{
		printf( "Status               0x%02x%s%s\n", (unsigned) status,
			( status & 0x40 ) ? " (outdoor sensor disconnected)" : "",
			( status & 0x80 ) ? " (rain counter overflow)" : "" );
	}
}

// --
