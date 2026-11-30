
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

	if ( ( text == end ) || ( *end ) || ( *text == '-' ) || ( parsed > limit ) )
	{
		return ( FALSE );
	}

	*number = parsed;

	return ( TRUE );
}

// --

static S32
Run( U8 protocol, int argc, char **argv )
{
	struct LegacyTarget target;
	struct USB2_Register *reg;

	const char *name;
	U32 index;
	U32 count;
	U32 wanted;
	S32 result;

	name = protocol == 2 ? "Palm Sync" : "ActiveSync";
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

		if ( ( ! Legacy_Match( &target, 1, protocol, TRUE ) ) || ( ! target.InputCount ) || ( ! target.OutputCount ) )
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
			reg = USB2_Reg_RegisterTags( USB2Tag_Reg_InterfaceID, &target.Interface.IFC_ID,
				USB2Tag_Reg_Title, name, TAG_END );

			if ( ! reg )
			{
				return ( FALSE );
			}

			result = Legacy_Sync( reg, &target, argc - 3, argv + 3 );

			Legacy_Unregister( reg );

			return ( result );
		}

		count++;
	}

	return ( ( argc == 2 ) && ( count ) );
}

// --

int
main( int argc, char **argv )
{
	struct IORequest *request;

	U8 protocol;
	S32 result;

	if ( ( argc < 2 ) || ( ( strcmp( argv[1], "activesync" ) ) && ( strcmp( argv[1], "palm" ) ) ) ||
		( ( argc != 2 ) && ( argc != 6 ) && ( argc != 7 ) ) )
	{
		puts( "USB2Legacy activesync|palm [INDEX INPUT OUTPUT LIMIT [PAIR]]" );

		return ( RETURN_WARN );
	}

	request = AllocSysObjectTags( ASOT_IOREQUEST, ASOIOR_Size, sizeof( *request ), TAG_END );

	if ( ! request )
	{
		return ( RETURN_FAIL );
	}

	protocol = ! strcmp( argv[1], "palm" ) ? 2 : 1;
	result = FALSE;

	if ( ! OpenDevice( "usb2.device", 0, request, 0 ) )
	{
		IUSB2 = (PTR) GetInterface( (PTR) request->io_Device, "main", 1, NULL );

		if ( IUSB2 )
		{
			result = Run( protocol, argc, argv );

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
