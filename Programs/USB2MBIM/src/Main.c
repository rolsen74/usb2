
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

int
main( void )
{
	struct IORequest *request;
	struct USB2_Interface ifc;

	S32 result;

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
			if ( USB2_Ifc_FindTags( USB2Tag_Find_Class, USBCLASS_CDC_Control, USB2Tag_Find_SubClass, MBIM_SUBCLASS,
				USB2Tag_Find_Copy, &ifc, TAG_END ) == &ifc )
			{
				result = MBIM_Probe( &ifc );
			}

			DropInterface( (PTR) IUSB2 );
		}

		CloseDevice( request );
	}

	if ( result )
	{
		FPrintf( ErrorOutput(), "USB2MBIM could not query a modem. Select its MBIM USB mode and release other clients.\n" );
	}

	FreeSysObject( ASOT_IOREQUEST, request );

	return ( result );
}

// --
