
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

// --

static const char Version[] __attribute__((used)) = "$VER: USB2Gamepads 1.0 (29.11.2026)";

// --

static S32
ShowGamepads( struct USB2IFace *usb2 )
{
	struct USB2_GamepadState *states;
	struct USB2_GamepadState *pad;
	struct USB2_GamepadCaps caps;

	U32 needed;
	U32 size;
	U32 index;
	U32 axis;

	needed = usb2->USB2_Attr_Get( 0, USB2Tag_Attr_HIDGamepads, NULL, 0 );

	if ( ! needed )
	{
		PutStr( "No USB2 HID gamepads found.\n" );

		return ( RETURN_OK );
	}

	states = AllocVecTags( needed, TAG_END );

	if ( ! states )
	{
		return ( RETURN_FAIL );
	}

	size = usb2->USB2_Attr_Get( 0, USB2Tag_Attr_HIDGamepads, states, needed );

	size = ( size < needed ) ? size : needed;

	for( index = 0; index < size / sizeof( *states ); index++ )
	{
		pad = &states[index];

		Printf( "Interface %08lx%08lx  buttons %08lx  hat %ld\n",
			(U32) ( pad->InterfaceID >> 32 ), (U32) pad->InterfaceID, pad->Buttons, (S32) pad->Hat );

		if ( usb2->USB2_Attr_Get( pad->InterfaceID, USB2Tag_Attr_HIDGamepadCaps, &caps, sizeof( caps ) ) == sizeof( caps ) )
		{
			Printf( "  Declared axes %02lx  buttons %08lx  hat %s\n",
				caps.AxisMask, caps.ButtonMask, ( caps.Flags & USB2_GAMEPAD_HAS_HAT ) ? "yes" : "no" );

			if ( caps.Flags & ( USB2_GAMEPAD_PID_OUTPUT | USB2_GAMEPAD_PID_FEATURE ) )
			{
				Printf( "  HID PID reports advertised%s%s\n",
					( caps.Flags & USB2_GAMEPAD_PID_OUTPUT ) ? " output" : "",
					( caps.Flags & USB2_GAMEPAD_PID_FEATURE ) ? " feature" : "" );
			}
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

	FreeVec( states );

	return ( RETURN_OK );
}

// --

int
main( void )
{
	struct IORequest *request;
	struct USB2IFace *usb2;

	S32 result;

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
			result = ShowGamepads( usb2 );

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
