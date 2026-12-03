
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include <proto/dos.h>
#include <proto/exec.h>
#include <interfaces/usb2.h>

#include <string.h>

// --

S32 USB2Gamepads_PID( struct USB2IFace *usb2, int argc, char **argv );

static const char Version[] __attribute__((used)) = "$VER: USB2Gamepads 1.1 (30.11.2026)";

// --

static S32
ShowGamepads( struct USB2IFace *usb2 )
{
	struct USB2_GamepadCollection *collections;
	struct USB2_GamepadState *pad;
	struct USB2_GamepadCaps *caps;

	U32 needed;
	U32 size;
	U32 index;
	U32 axis;

	needed = usb2->USB2_Attr_Get( 0, USB2Tag_Attr_HIDGamepadCollections, NULL, 0 );

	if ( ! needed )
	{
		PutStr( "No USB2 HID gamepads found.\n" );

		return ( RETURN_OK );
	}

	collections = AllocVecTags( needed, TAG_END );

	if ( ! collections )
	{
		return ( RETURN_FAIL );
	}

	size = usb2->USB2_Attr_Get( 0, USB2Tag_Attr_HIDGamepadCollections, collections, needed );

	size = ( size < needed ) ? size : needed;

	for( index = 0; index < size / sizeof( *collections ); index++ )
	{
		pad = &collections[index].State;
		caps = &collections[index].Caps;

		Printf( "Interface %08lx%08lx  collection %lu  buttons %08lx  hat %ld\n",
			(U32) ( pad->InterfaceID >> 32 ), (U32) pad->InterfaceID, collections[index].Collection,
			pad->Buttons, (S32) pad->Hat );

		Printf( "  Declared axes %02lx  buttons %08lx  hat %s\n",
			caps->AxisMask, caps->ButtonMask, ( caps->Flags & USB2_GAMEPAD_HAS_HAT ) ? "yes" : "no" );

		if ( caps->Flags & ( USB2_GAMEPAD_PID_OUTPUT | USB2_GAMEPAD_PID_FEATURE ) )
		{
			Printf( "  HID PID reports advertised%s%s\n",
				( caps->Flags & USB2_GAMEPAD_PID_OUTPUT ) ? " output" : "",
				( caps->Flags & USB2_GAMEPAD_PID_FEATURE ) ? " feature" : "" );
		}

		if ( ! pad->Sequence )
		{
			PutStr( "  Waiting for the first input report.\n" );
		}

		for( axis = 0; axis < USB2_GAMEPAD_AXES; axis++ )
		{
			if ( pad->AxisMask & ( 1U << axis ) )
			{
				Printf( "  Axis %lu = %ld\n", axis, (S32) pad->Axes[axis] );
			}
		}
	}

	FreeVec( collections );

	return ( RETURN_OK );
}

// --

int
main( int argc, char **argv )
{
	struct IORequest *request;
	struct USB2IFace *usb2;

	S32 result;

	if ( ( argc > 1 ) && ( ( strcmp( argv[1], "PID" ) ) ||
		( ( argc != 2 ) && ( ( argc != 4 ) || ( ( strcmp( argv[2], "POOL" ) ) && ( strcmp( argv[2], "GAIN" ) ) ) ) &&
			( ( argc != 5 ) || ( ( strcmp( argv[2], "GET" ) ) && ( strcmp( argv[2], "SET" ) ) && ( strcmp( argv[2], "GAIN" ) ) ) ) ) ) )
	{
		PutStr( "USB2Gamepads [PID [GET|SET SELECTOR FILE | POOL SELECTOR | GAIN SELECTOR [VALUE]]]\n" );

		return ( RETURN_WARN );
	}

	result = RETURN_FAIL;

	request = AllocSysObjectTags( ASOT_IOREQUEST, ASOIOR_Size, sizeof( *request ), TAG_END );

	if ( ! request )
	{
		return ( result );
	}

	if ( ! OpenDevice( "usb2.device", 0, request, 0 ) )
	{
		usb2 = (PTR) GetInterface( (PTR) request->io_Device, "main", 1, NULL );

		if ( usb2 )
		{
			result = ( argc == 1 ) ? ShowGamepads( usb2 ) : USB2Gamepads_PID( usb2, argc, argv );

			DropInterface( (PTR) usb2 );
		}

		CloseDevice( request );
	}
	else
	{
		FPrintf( ErrorOutput(), "USB2Gamepads needs a running USB2 stack.\n" );
	}

	FreeSysObject( ASOT_IOREQUEST, request );

	return ( result );
}

// --
