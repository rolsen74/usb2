
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"

// --

SEC_CODE static S32
MatchAlias( const char *alias, const char *expected )
{
	while( ( *alias ) && ( *alias == *expected ) )
	{
		alias++;
		expected++;
	}

	return ( *alias == *expected );
}

// --


SEC_CODE S32
Serial_Binding( const struct USB2_DriverMessage *msg )
{
	const struct Library *usb2;

	const char *alias;
	S32 acm;

	usb2 = msg->IUSB2->Data.LibBase;
	alias = NULL;
	// Protocol FF is the RNDIS Ethernet match.
	acm = ( ( msg->InterfaceDescriptor->InterfaceClass == USBCLASS_CDC_Control ) &&
		( msg->InterfaceDescriptor->InterfaceSubClass == SERIAL_ACM_SUBCLASS ) &&
		( msg->InterfaceDescriptor->InterfaceProtocol != 0xff ) );

	// The class alias is available from usb2.device 1.64.
	if ( ( usb2 ) && ( ( usb2->lib_Version > 1 ) ||
		( ( usb2->lib_Version == 1 ) && ( usb2->lib_Revision >= 64 ) ) ) )
	{
		alias = msg->ClassAlias;
	}

	if ( ( alias ) && ( *alias ) )
	{
		if ( MatchAlias( alias, "pl2303" ) )
		{
			return ( SERIAL_BIND_PL2303 );
		}

		return ( ( ( MatchAlias( alias, "cdc-acm" ) ) && ( acm ) ) ? SERIAL_BIND_ACM : -1 );
	}

	// Preserve binding for the original class files.
	if ( ( msg->VendorID == SERIAL_PL2303_VENDOR ) && ( msg->DeviceID == SERIAL_PL2303_PRODUCT ) )
	{
		return ( FALSE );
	}

	return ( acm ? TRUE : -1 );
}

// --
