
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

static const char Version[] __attribute__((used)) = "$VER: USB2MBIM 1.2 (1.12.2026)";

// --

static U16
FindModem( struct USB2_Interface *ifc, enum MBIMProbeMode mode )
{
	U32 index;
	U16 minimum;
	U16 size;

	minimum = mode == MBIM_PROBE_SIGNAL ? MBIM_COMMAND_HEADER + MBIM_SIGNAL_INFO_SIZE : MBIM_CONTROL_MIN;

	if ( mode == MBIM_PROBE_PACKET_SERVICE )
	{
		minimum = MBIM_COMMAND_HEADER + MBIM_PACKET_SERVICE_INFO_SIZE;
	}
	else if ( mode == MBIM_PROBE_PACKET_STATISTICS )
	{
		minimum = MBIM_COMMAND_HEADER + MBIM_PACKET_STATISTICS_INFO_SIZE;
	}
	else if ( mode == MBIM_PROBE_SUBSCRIBER_READY )
	{
		minimum = MBIM_COMMAND_HEADER + MBIM_SUBSCRIBER_READY_INFO_SIZE;
	}
	else if ( mode == MBIM_PROBE_REGISTER )
	{
		minimum = MBIM_COMMAND_HEADER + MBIM_REGISTER_INFO_SIZE;
	}
	else if ( mode == MBIM_PROBE_PIN_LIST )
	{
		minimum = MBIM_COMMAND_HEADER + MBIM_PIN_LIST_INFO_SIZE;
	}
	else if ( mode == MBIM_PROBE_HOME_PROVIDER )
	{
		minimum = MBIM_COMMAND_HEADER + MBIM_PROVIDER_INFO_SIZE;
	}
	else if ( ( mode == MBIM_PROBE_IPV4_CONFIGURATION ) || ( mode == MBIM_PROBE_IPV6_CONFIGURATION ) )
	{
		minimum = MBIM_COMMAND_HEADER + MBIM_IP_INFO_SIZE;
	}

	for ( index = 0; USB2_Ifc_FindTags( USB2Tag_Find_Class, USBCLASS_CDC_Control,
		USB2Tag_Find_SubClass, MBIM_SUBCLASS, USB2Tag_Find_SeeClaimed, FALSE,
		USB2Tag_Find_Index, index, USB2Tag_Find_Copy, ifc, TAG_END ) == ifc; index++ )
	{
		size = MBIM_ControlSize( ifc, mode != MBIM_PROBE_CAPABILITIES );

		if ( size >= minimum )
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

	S32 result;
	U16 size;

	mode = MBIM_PROBE_CAPABILITIES;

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
		FPrintf( ErrorOutput(), "Usage: USB2MBIM [radio-state | set-radio on|off | signal-state | packet-service | packet-statistics | subscriber-ready | pin-state | register-state | pin-list | home-provider | device-services | preferred-providers | visible-providers | provisioned-contexts | sms-configuration | ipv4-configuration | ipv6-configuration]\n" );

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
			size = FindModem( &ifc, mode );

			if ( size )
			{
				result = MBIM_Probe( &ifc, size, mode );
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
