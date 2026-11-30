
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Legacy.h"

// --

struct USB2IFace *IUSB2;

// --

S32
Legacy_Number( const char *text, U32 limit, U32 *number )
{
	char *end;
	unsigned long parsed;

	parsed = strtoul( text, &end, ( text[0] == '0' && ( text[1] == 'x' || text[1] == 'X' ) ) ? 16 : 10 );

	if ( ( text == end ) || ( *end ) || ( ( *text < '0' ) || ( *text > '9' ) ) || ( parsed > limit ) )
	{
		return ( FALSE );
	}

	*number = parsed;

	return ( TRUE );
}

// --

static S32
Run( enum LegacyMode mode, int argc, char **argv )
{
	struct LegacyTarget target;
	struct USB2_Register *reg;

	static const char *const names[] = { NULL, "ActiveSync", "Palm Sync", "Wireless USB Wire Adapter",
		"Wireless USB Cable Association", "Content Security", "Personal Healthcare", "USB Type-C Bridge", "MCTP over USB",
		"I3C Device", "USB IrDA Bridge" };

	const char *name;
	U8 base_class;
	U8 subclass;
	U8 protocol;
	U32 index;
	U32 count;
	U32 wanted;
	S32 result;
	S32 matched;

	subclass = mode == LEGACY_CBAF ? 3 : ( mode == LEGACY_WAMP ? 2 : 1 );
	protocol = ( mode == LEGACY_WAMP || mode == LEGACY_PALM ) ? 2 : 1;
	base_class = USBCLASS_Miscellaneous;

	if ( mode == LEGACY_IRDA )
	{
		base_class = USBCLASS_Application_Specific;
		subclass = 2;
		protocol = 0;
	}
	else if ( mode >= LEGACY_CONTENT_SECURITY )
	{
		base_class = mode == LEGACY_CONTENT_SECURITY ? USBCLASS_Content_Security :
			( mode == LEGACY_HEALTHCARE ? USBCLASS_Personal_Healthcase : ( mode == LEGACY_BRIDGE ? 0x12 :
				( mode == LEGACY_MCTP ? 0x14 : 0x3c ) ) );
		subclass = 0;
		protocol = mode == LEGACY_MCTP ? 1 : 0;
	}

	name = names[mode];
	wanted = 0;
	count = 0;

	if ( ( argc > 2 ) && ( ! Legacy_Number( argv[2], LEGACY_LIMIT, &wanted ) ) )
	{
		return ( FALSE );
	}

	for ( index = 0; ; index++ )
	{
		memset( &target, 0, sizeof( target ) );

		if ( ! USB2_Ifc_FindTags( USB2Tag_Find_Index, index, USB2Tag_Find_Copy, &target.Interface, TAG_END ) )
		{
			break;
		}

		matched = Legacy_Match( &target, base_class, subclass, protocol, mode <= LEGACY_WAMP );

		if ( ( ! matched ) && ( mode == LEGACY_MCTP ) )
		{
			target.InputCount = 0;
			target.OutputCount = 0;

			matched = Legacy_Match( &target, base_class, 1, protocol, FALSE );
		}

		if ( ( ! matched ) ||
			( ( subclass == 1 ) && ( ( ! target.InputCount ) || ( ! target.OutputCount ) ) ) ||
			( ( ( mode == LEGACY_MCTP ) || ( mode == LEGACY_IRDA ) ) &&
				( ( target.InputCount != 1 ) || ( target.OutputCount != 1 ) ) ) )
		{
			continue;
		}

		if ( argc == 2 )
		{
			printf( "%u  %04X:%04X  interface %u  %s\n", (unsigned) count,
				(unsigned) LE_SWAP16( target.Device.VendorID ), (unsigned) LE_SWAP16( target.Device.DeviceID ),
				(unsigned) target.Interface.IFC_Num, name );
		}
		else if ( count == wanted )
		{
			if ( ( mode == LEGACY_WAMP ) && ( argc == 3 ) )
			{
				return ( Legacy_WAMP( NULL, &target, 0, NULL ) );
			}

			if ( ( mode == LEGACY_CONTENT_SECURITY ) && ( argc == 3 ) )
			{
				return ( Legacy_ContentSecurity( NULL, &target, 0, NULL ) );
			}

			if ( ( mode == LEGACY_BRIDGE ) && ( argc == 3 ) )
			{
				return ( Legacy_Bridge( NULL, &target, 0, NULL ) );
			}

			reg = USB2_Reg_RegisterTags( USB2Tag_Reg_InterfaceID, &target.Interface.IFC_ID,
				USB2Tag_Reg_Title, name, TAG_END );

			if ( ! reg )
			{
				return ( FALSE );
			}

			if ( mode == LEGACY_WAMP )
			{
				result = Legacy_WAMP( reg, &target, argc - 3, argv + 3 );
			}
			else if ( mode == LEGACY_CBAF )
			{
				result = Legacy_CBAF( reg, &target, argc - 3, argv + 3 );
			}
			else if ( mode == LEGACY_CONTENT_SECURITY )
			{
				result = Legacy_ContentSecurity( reg, &target, argc - 3, argv + 3 );
			}
			else if ( mode == LEGACY_HEALTHCARE )
			{
				result = Legacy_Healthcare( reg, &target, argc - 3, argv + 3 );
			}
			else if ( mode == LEGACY_BRIDGE )
			{
				result = Legacy_Bridge( reg, &target, argc - 3, argv + 3 );
			}
			else if ( mode == LEGACY_MCTP )
			{
				result = Legacy_MCTP( reg, &target, argc - 3, argv + 3 );
			}
			else if ( mode == LEGACY_IRDA )
			{
				result = Legacy_IrDA( reg, &target, argc - 3, argv + 3 );
			}
			else if ( mode == LEGACY_I3C )
			{
				result = Legacy_I3C( reg, &target, argc - 3, argv + 3 );
			}
			else
			{
				result = Legacy_Sync( reg, &target, argc - 3, argv + 3 );
			}

			Legacy_Unregister( reg );

			return ( result );
		}

		count++;
	}

	return ( ( argc == 2 ) && ( count ) );
}

// --

static enum LegacyMode
Mode( int argc, char **argv )
{
	if ( argc < 2 )
	{
		return ( 0 );
	}

	if ( ( ! strcmp( argv[1], "wamp" ) ) && ( argc <= 4 ) )
	{
		return ( LEGACY_WAMP );
	}

	if ( ( ! strcmp( argv[1], "cbaf" ) ) && ( ( argc <= 3 ) || ( argc == 6 ) ) )
	{
		return ( LEGACY_CBAF );
	}

	if ( ( ! strcmp( argv[1], "content" ) ) && ( argc <= 6 ) )
	{
		return ( LEGACY_CONTENT_SECURITY );
	}

	if ( ( ! strcmp( argv[1], "phdc" ) ) &&
		( ( argc == 2 ) || ( argc == 3 ) || ( argc == 7 ) || ( argc == 8 ) ) )
	{
		return ( LEGACY_HEALTHCARE );
	}

	if ( ( ! strcmp( argv[1], "bridge" ) ) && ( argc <= 5 ) )
	{
		return ( LEGACY_BRIDGE );
	}

	if ( ( ! strcmp( argv[1], "mctp" ) ) && ( ( argc == 2 ) || ( argc == 5 ) ) )
	{
		return ( LEGACY_MCTP );
	}

	if ( ( ! strcmp( argv[1], "i3c" ) ) &&
		( ( argc == 2 ) || ( argc == 4 ) || ( argc == 5 ) || ( argc == 7 ) ) )
	{
		return ( LEGACY_I3C );
	}

	if ( ( ! strcmp( argv[1], "irda" ) ) && ( argc <= 7 ) )
	{
		return ( LEGACY_IRDA );
	}

	if ( ( argc != 2 ) && ( argc != 6 ) && ( argc != 7 ) )
	{
		return ( 0 );
	}

	if ( ! strcmp( argv[1], "activesync" ) )
	{
		return ( LEGACY_ACTIVESYNC );
	}

	if ( ! strcmp( argv[1], "palm" ) )
	{
		return ( LEGACY_PALM );
	}

	return ( 0 );
}

// --

int
main( int argc, char **argv )
{
	struct IORequest *request;
	enum LegacyMode mode;

	S32 result;

	mode = Mode( argc, argv );

	if ( ! mode )
	{
		puts( "USB2Legacy activesync|palm [INDEX INPUT OUTPUT LIMIT [PAIR]]\nUSB2Legacy wamp [INDEX [RPIPE]]"
			"\nUSB2Legacy cbaf [INDEX [get|send DATAINDEX FILE]]"
			"\nUSB2Legacy content [INDEX [get CHANNEL | set CHANNEL METHOD | notify]]"
			"\nUSB2Legacy phdc [INDEX [exchange INPUT OUTPUT LIMIT [PAIR]]]"
			"\nUSB2Legacy bridge [INDEX [capabilities|status CONNECTOR]]"
			"\nUSB2Legacy mctp [INDEX send|receive FILE]"
			"\nUSB2Legacy i3c [INDEX [capabilities FILE | targets FILE | init | notify | exchange INPUT OUTPUT LIMIT]]"
			"\nUSB2Legacy irda [INDEX [receiving | receive FILE | send FILE [SPEED [BOFS]]]]" );

		return ( RETURN_WARN );
	}

	request = AllocSysObjectTags( ASOT_IOREQUEST, ASOIOR_Size, sizeof( *request ), TAG_END );

	if ( ! request )
	{
		return ( RETURN_FAIL );
	}

	result = FALSE;

	if ( ! OpenDevice( "usb2.device", 0, request, 0 ) )
	{
		IUSB2 = (PTR) GetInterface( (PTR) request->io_Device, "main", 1, NULL );

		if ( IUSB2 )
		{
			result = Run( mode, argc, argv );

			DropInterface( (PTR) IUSB2 );
		}

		CloseDevice( request );
	}

	FreeSysObject( ASOT_IOREQUEST, request );

	if ( ! result )
	{
		fputs( "USB2Legacy: no matching interface, invalid arguments, or transfer failed.\n", stderr );
	}

	return ( result ? RETURN_OK : RETURN_FAIL );
}

// --
