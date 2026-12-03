
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Session.h"
#include <stdlib.h>

// --

#define NCM_SUBCLASS 0x0d
#define MBIM_SUBCLASS 0x0e
#define MBIM_CONTROL_ALTERNATE 1

// --

struct USB2IFace *IUSB2;

static const char Version[] __attribute__((used)) = "$VER: USB2MBIM 1.6 (3.12.2026)";

// --

static U16
ControlSize( const struct USB2_Interface *ifc, U8 *alternate )
{
	U8 *buffer;
	const U8 *desc;
	U32 size;
	U16 limit;
	BOOL ncm;
	BOOL mbim;

	if ( ( USB2_Attr_Get( ifc->FKT_ID, USB2Tag_Attr_ConfigSize, &size, sizeof( size ) ) != sizeof( size ) ) ||
		( size < 9 ) || ( size > 65535 ) )
	{
		return ( 0 );
	}

	buffer = AllocVecTags( size, TAG_END );

	if ( ! buffer )
	{
		return ( 0 );
	}

	limit = 0;
	ncm = FALSE;
	mbim = FALSE;
	*alternate = 0;

	if ( USB2_Attr_Get( ifc->FKT_ID, USB2Tag_Attr_ConfigDesc, buffer, size ) == size )
	{
		for( desc = buffer; ( size >= 2 ) && ( desc[0] >= 2 ) && ( desc[0] <= size ); desc += desc[0] )
		{
			if ( desc[1] == DSCTYPE_Interface )
			{
				mbim = FALSE;

				if ( ( desc[0] >= 9 ) && ( desc[2] == ifc->IFC_Num ) && ( desc[5] == USBCLASS_CDC_Control ) )
				{
					if ( ! desc[3] )
					{
						ncm = desc[6] == NCM_SUBCLASS;
					}

					*alternate = desc[3];
					mbim = ( desc[6] == MBIM_SUBCLASS ) && ( ! desc[7] ) &&
						( ( ! desc[3] ) || ( ( ncm ) && ( desc[3] == MBIM_CONTROL_ALTERNATE ) ) );
				}
			}
			else if ( ( mbim ) && ( desc[0] >= 12 ) && ( desc[1] == 0x24 ) && ( desc[2] == 0x1b ) )
			{
				limit = desc[5] | ( (U16) desc[6] << 8 );
				break;
			}

			size -= desc[0];
		}
	}

	FreeVec( buffer );

	return ( ( limit > MBIM_CONTROL_MAX ) ? MBIM_CONTROL_MAX : limit );
}

// --

static U16
FindModem( struct USB2_Interface *ifc, U32 subclass, U8 *alternate )
{
	U32 index;
	U16 size;

	for ( index = 0; USB2_Ifc_FindTags( USB2Tag_Find_Class, USBCLASS_CDC_Control,
		USB2Tag_Find_SubClass, subclass, USB2Tag_Find_SeeClaimed, FALSE,
		USB2Tag_Find_Index, index, USB2Tag_Find_Copy, ifc, TAG_END ) == ifc; index++ )
	{
		size = ControlSize( ifc, alternate );

		if ( size >= MBIM_CONTROL_MIN )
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
	enum MBIMProbeMode mode;

	U32 session_id;
	S32 result;
	U16 size;
	U8 alternate;

	if ( ( argc > 1 ) && ( ! strcmp( argv[1], "stream" ) ) )
	{
		return ( MBIM_StreamTool( argc, argv ) );
	}

	mode = MBIM_PROBE_CAPABILITIES;
	session_id = 0;

	if ( ( argc == 2 ) && ( ! strcmp( argv[1], "radio-state" ) ) )
	{
		mode = MBIM_PROBE_RADIO;
	}
	else if ( ( argc == 3 ) && ( ! strcmp( argv[1], "set-radio" ) ) &&
		( ( ! strcmp( argv[2], "on" ) ) || ( ! strcmp( argv[2], "off" ) ) ) )
	{
		mode = ! strcmp( argv[2], "on" ) ? MBIM_PROBE_RADIO_ON : MBIM_PROBE_RADIO_OFF;
	}
	else if ( ( argc == 2 ) && ( ! strcmp( argv[1], "signal-state" ) ) )
	{
		mode = MBIM_PROBE_SIGNAL;
	}
	else if ( ( argc == 2 ) && ( ! strcmp( argv[1], "packet-service" ) ) )
	{
		mode = MBIM_PROBE_PACKET_SERVICE;
	}
	else if ( ( argc == 2 ) && ( ! strcmp( argv[1], "packet-statistics" ) ) )
	{
		mode = MBIM_PROBE_PACKET_STATISTICS;
	}
	else if ( ( argc == 2 ) && ( ! strcmp( argv[1], "subscriber-ready" ) ) )
	{
		mode = MBIM_PROBE_SUBSCRIBER_READY;
	}
	else if ( ( argc == 2 ) && ( ! strcmp( argv[1], "pin-state" ) ) )
	{
		mode = MBIM_PROBE_PIN;
	}
	else if ( ( argc == 2 ) && ( ! strcmp( argv[1], "unlock-pin" ) ) )
	{
		mode = MBIM_PROBE_UNLOCK_PIN;
	}
	else if ( ( argc == 2 ) && ( ! strcmp( argv[1], "register-state" ) ) )
	{
		mode = MBIM_PROBE_REGISTER;
	}
	else if ( ( argc == 2 ) && ( ! strcmp( argv[1], "pin-list" ) ) )
	{
		mode = MBIM_PROBE_PIN_LIST;
	}
	else if ( ( argc == 2 ) && ( ! strcmp( argv[1], "home-provider" ) ) )
	{
		mode = MBIM_PROBE_HOME_PROVIDER;
	}
	else if ( ( argc == 2 ) && ( ! strcmp( argv[1], "device-services" ) ) )
	{
		mode = MBIM_PROBE_DEVICE_SERVICES;
	}
	else if ( ( argc == 2 ) && ( ! strcmp( argv[1], "preferred-providers" ) ) )
	{
		mode = MBIM_PROBE_PREFERRED_PROVIDERS;
	}
	else if ( ( argc == 2 ) && ( ! strcmp( argv[1], "visible-providers" ) ) )
	{
		mode = MBIM_PROBE_VISIBLE_PROVIDERS;
	}
	else if ( ( ( argc == 2 ) || ( argc == 3 ) ) && ( ! strcmp( argv[1], "packet-filters" ) ) )
	{
		mode = MBIM_PROBE_PACKET_FILTERS;

		if ( argc == 3 )
		{
			unsigned long parsed;

			parsed = strtoul( argv[2], NULL, 10 );

			if ( ( ! argv[2][0] ) || ( argv[2][strspn( argv[2], "0123456789" )] ) || ( parsed > 255 ) )
			{
				FPrintf( ErrorOutput(), "Use a decimal MBIM session ID from 0 to 255.\n" );

				return ( RETURN_FAIL );
			}

			session_id = parsed;
		}
	}
	else if ( ( argc == 2 ) && ( ! strcmp( argv[1], "provisioned-contexts" ) ) )
	{
		mode = MBIM_PROBE_PROVISIONED_CONTEXTS;
	}
	else if ( ( argc == 2 ) && ( ! strcmp( argv[1], "sms-configuration" ) ) )
	{
		mode = MBIM_PROBE_SMS_CONFIGURATION;
	}
	else if ( ( argc == 2 ) && ( ! strcmp( argv[1], "ipv4-configuration" ) ) )
	{
		mode = MBIM_PROBE_IPV4_CONFIGURATION;
	}
	else if ( ( argc == 2 ) && ( ! strcmp( argv[1], "ipv6-configuration" ) ) )
	{
		mode = MBIM_PROBE_IPV6_CONFIGURATION;
	}
	else if ( argc > 1 )
	{
		FPrintf( ErrorOutput(), "Usage: USB2MBIM [radio-state | set-radio on|off | signal-state | packet-service | packet-statistics | subscriber-ready | pin-state | unlock-pin | register-state | pin-list | home-provider | device-services | preferred-providers | visible-providers | provisioned-contexts | packet-filters [SESSION] | sms-configuration | ipv4-configuration | ipv6-configuration]\n" );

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
			size = FindModem( &ifc, MBIM_SUBCLASS, &alternate );

			if ( ! size )
			{
				size = FindModem( &ifc, NCM_SUBCLASS, &alternate );
			}

			if ( size )
			{
				result = MBIM_Probe( &ifc, size, alternate, mode, session_id );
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
