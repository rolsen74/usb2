
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"

// --

SEC_CODE S32
Serial_Binding( const struct USB2_DriverMessage *msg )
{
	return ( ( ( msg->VendorID == 0x0403 ) &&
		( ( msg->DeviceID == 0x6001 ) || ( msg->DeviceID == 0xfe72 ) ) &&
		( msg->InterfaceDescriptor->InterfaceClass == 0xff ) &&
		( ! msg->InterfaceDescriptor->InterfaceNumber ) ) ? SERIAL_BIND_FTDI : -1 );
}

// --
