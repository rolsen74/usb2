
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

// --

struct USB2IFace *IUSB2;

static const char Version[] __attribute__((used)) = "$VER: USB2Weather 1.0 (30.11.2026)";

enum
{
	ARG_DEVICE,
	ARG_SOLAR,
	ARG_COUNT
};

// --

int
main( void )
{
	struct RDArgs *args;
	struct MsgPort *port;
	struct IORequest *request;
	struct WeatherDevice device;

	LONG options[ARG_COUNT];
	U8 record[WEATHER_SOLAR_SIZE];
	S32 index;
	S32 error;
	S32 result;
	BOOL solar;

	options[ARG_DEVICE] = 0;
	options[ARG_SOLAR] = 0;
	port = NULL;
	request = NULL;
	result = RETURN_FAIL;
	device.Reg = NULL;
	device.In = NULL;

	args = ReadArgs( "DEVICE/K/N,SOLAR/S", options, NULL );

	if ( ! args )
	{
		PrintFault( IoErr(), "USB2Weather" );

		return ( result );
	}

	index = options[ARG_DEVICE] ? *(LONG *) options[ARG_DEVICE] : 0;
	solar = ( options[ARG_SOLAR] != 0 );

	if ( index < 0 )
	{
		FPrintf( ErrorOutput(), "DEVICE requires a nonnegative index.\n" );

		goto bailout;
	}

	port = AllocSysObjectTags( ASOT_PORT, TAG_END );

	if ( ! port )
	{
		goto bailout;
	}

	request = AllocSysObjectTags( ASOT_IOREQUEST, ASOIOR_Size, sizeof( *request ),
		ASOIOR_ReplyPort, port, TAG_END );

	if ( ! request )
	{
		goto bailout;
	}

	error = OpenDevice( "usb2.device", 0, request, 0 );

	if ( error )
	{
		FPrintf( ErrorOutput(), "Could not open usb2.device (%ld).\n", error );

		goto bailout;
	}

	IUSB2 = (PTR) GetInterface( (PTR) request->io_Device, "main", 1, NULL );

	if ( IUSB2 )
	{
		if ( ( Weather_Open( &device, index ) ) && ( Weather_Read( &device, solar, record ) ) )
		{
			Weather_Print( record, solar );

			result = RETURN_OK;
		}

		Weather_Close( &device );

		DropInterface( (PTR) IUSB2 );
	}
	else
	{
		FPrintf( ErrorOutput(), "Could not open the usb2.device main interface.\n" );
	}

	CloseDevice( request );

bailout:

	if ( request )
	{
		FreeSysObject( ASOT_IOREQUEST, request );
	}

	if ( port )
	{
		FreeSysObject( ASOT_PORT, port );
	}

	FreeArgs( args );

	return ( result );
}

// --
