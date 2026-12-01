
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Session.h"

// --

struct USB2IFace *IUSB2;

static const char Version[] __attribute__((used)) = "$VER: USB2MBIM 1.0 (29.11.2026)";

// --

static U16
FindModem( struct USB2_Interface *ifc, BOOL native_only )
{
	U32 index;
	U16 size;

	for ( index = 0; USB2_Ifc_FindTags( USB2Tag_Find_Class, USBCLASS_CDC_Control,
		USB2Tag_Find_SubClass, MBIM_SUBCLASS, USB2Tag_Find_SeeClaimed, FALSE,
		USB2Tag_Find_Index, index, USB2Tag_Find_Copy, ifc, TAG_END ) == ifc; index++ )
	{
		size = MBIM_ControlSize( ifc, native_only );

		if ( size >= 64 )
		{
			return ( size );
		}
	}

	return ( 0 );
}

// --

int
main( int argc, char **argv )
{
	struct IORequest *request;
	struct USB2_Interface ifc;

	S32 result;
	BOOL radio_state;
	U16 size;

	radio_state = ( argc == 2 ) && ( ! strcmp( argv[1], "radio-state" ) );

	if ( ( argc > 1 ) && ( ! radio_state ) )
	{
		FPrintf( ErrorOutput(), "Usage: USB2MBIM [radio-state]\n" );

		return ( RETURN_FAIL );
	}

	result = RETURN_FAIL;

	request = AllocSysObjectTags( ASOT_IOREQUEST, ASOIOR_Size, sizeof( *request ), TAG_END );

	if ( ! request )
	{
		return ( result );
	}

	if ( ! OpenDevice( "usb2.device", 0, request, 0 ) )
	{
		IUSB2 = (PTR) GetInterface( (PTR) request->io_Device, "main", 1, NULL );

		if ( IUSB2 )
		{
			size = FindModem( &ifc, radio_state );

			if ( size )
			{
				result = MBIM_Probe( &ifc, size, radio_state );
			}

			DropInterface( (PTR) IUSB2 );
		}

		CloseDevice( request );
	}

	if ( result )
	{
		FPrintf( ErrorOutput(), "USB2MBIM probe did not complete. Check MBIM mode and interface ownership.\n" );
	}

	FreeSysObject( ASOT_IOREQUEST, request );

	return ( result );
}

// --
