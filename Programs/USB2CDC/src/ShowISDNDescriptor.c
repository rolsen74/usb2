
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include <interfaces/usb2cdc.h>
#include <stdio.h>
#include "../../../inc_Private/usb2_cdc_isdn.h"

// --

void
ShowISDNDescriptor( const U8 *desc )
{
	U32 child;

	switch ( desc[2] )
	{
		case CDC_ISDN_MANAGEMENT:
		{
			printf( "ISDN unit parameter requests: Get%s%s%s\n",
				( desc[3] & CDC_ISDN_SET ) ? ", Set" : "",
				( desc[3] & CDC_ISDN_CLEAR ) ? ", Clear" : "",
				( desc[3] & CDC_ISDN_NONVOLATILE ) ? " (non-volatile storage)" : "" );

			return;
		}

		case CDC_ISDN_USB_TERMINAL:
		{
			printf( "USB terminal %u, input interface %u, output interface %u, wrapper %s",
				(unsigned) desc[3], (unsigned) desc[4], (unsigned) desc[5], ( desc[6] & 1 ) ? "yes" : "no" );

			child = 7;
			break;
		}

		case CDC_ISDN_NETWORK_TERMINAL:
		{
			printf( "Network channel terminal %u, physical interface type %u, channel %u, string index %u\n",
				(unsigned) desc[3], (unsigned) desc[6], (unsigned) desc[5], (unsigned) desc[4] );

			return;
		}

		case CDC_ISDN_PROTOCOL_UNIT:
		{
			printf( "Protocol unit %u, protocol 0x%02X", (unsigned) desc[3], (unsigned) desc[4] );

			child = 5;
			break;
		}

		case CDC_ISDN_EXTENSION_UNIT:
		{
			printf( "Extension unit %u, code 0x%02X, string index %u",
				(unsigned) desc[3], (unsigned) desc[4], (unsigned) desc[5] );

			child = 6;
			break;
		}

		default:
		{
			return;
		}
	}

	fputs( ", child entity IDs", stdout );

	for ( ; child < desc[0]; child++ )
	{
		printf( " %u", (unsigned) desc[child] );
	}

	putchar( '\n' );
}

// --

void
ShowISDNEndpoint( const U8 *desc )
{
	static const char *const types[] = { "control", "isochronous", "bulk", "interrupt" };

	printf( "  Endpoint 0x%02X, %s %s\n", (unsigned) desc[2], types[desc[3] & EPATT_Type_Mask],
		( desc[2] & EPADR_Dir_Mask ) ? "IN" : "OUT" );
}

// --
