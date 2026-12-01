
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/CDC.h"
#include "../../../inc_Private/usb2_cdc_isdn.h"

// --

static const char *const Titles[] =
{
	[0x01] = "CDC Direct Line Control",
	[0x03] = "CDC Telephone Control",
	[0x04] = "CDC Multi-Channel Control (ISDN)",
	[0x05] = "CDC CAPI Control",
	[0x07] = "CDC ATM Networking Control",
	[0x08] = "CDC Wireless Handset Control",
	[0x09] = "CDC Device Management",
	[0x0A] = "CDC Mobile Direct Line",
	[0x0B] = "CDC OBEX",
};

static const struct CDCControlRule Rules[] =
{
	// PSTN 1.2, Direct Line Control Model
	{ 0x01, USB2_CDC_WRITE, 0x10, 0, 0, 1 },
	{ 0x01, USB2_CDC_WRITE, 0x11, 0, 0, 2 },
	{ 0x01, USB2_CDC_WRITE, 0x12, 0, 0, 65535 },
	{ 0x01, USB2_CDC_WRITE, 0x13, 0, 0, 65535 },
	{ 0x01, USB2_CDC_WRITE, 0x14, 0, 0, 65535 },
	{ 0x01, USB2_CDC_WRITE, 0x15, 0, 0, 65535 },

	// CDC Telephone Control
	{ 0x03, USB2_CDC_WRITE, 0x00, 1, 65535, 0 },
	{ 0x03, USB2_CDC_READ, 0x01, 0, 65535, 0 },
	{ 0x03, USB2_CDC_WRITE, 0x02, 2, 2, 65535 },
	{ 0x03, USB2_CDC_READ, 0x03, 2, 2, 65535 },
	{ 0x03, USB2_CDC_WRITE, 0x04, 0, 0, 65535 },
	{ 0x03, USB2_CDC_WRITE, 0x30, 4, 4, 0 },
	{ 0x03, USB2_CDC_READ, 0x31, 4, 4, 0 },
	{ 0x03, USB2_CDC_WRITE, 0x32, 0, 0, 2 },
	{ 0x03, USB2_CDC_READ, 0x33, 2, 2, 0 },
	{ 0x03, USB2_CDC_WRITE, 0x34, 0, 1, 4 },
	{ 0x03, USB2_CDC_READ, 0x35, 10, 65535, 0 },
	{ 0x03, USB2_CDC_WRITE, 0x36, 1, 65535, 0 },

	// CDC Multi-Channel Control (ISDN)
	{ 0x04, USB2_CDC_WRITE, CDC_ISDN_SET_UNIT, 1, 65535, 65535 },
	{ 0x04, USB2_CDC_READ, CDC_ISDN_GET_UNIT, 1, 65535, 65535 },
	{ 0x04, USB2_CDC_WRITE, CDC_ISDN_CLEAR_UNIT, 0, 0, 65535 },

	// CDC CAPI Control
	{ 0x05, USB2_CDC_READ, 0x3A, 64, 64, 0 },

	// CDC ATM Networking Control
	{ 0x07, USB2_CDC_WRITE, 0x00, 1, 65535, 0 },
	{ 0x07, USB2_CDC_READ, 0x01, 0, 65535, 0 },
	{ 0x07, USB2_CDC_WRITE, 0x50, 0, 0, 3 },
	{ 0x07, USB2_CDC_READ, 0x51, 4, 4, 6 },
	{ 0x07, USB2_CDC_WRITE, 0x52, 3, 3, 0 },
	{ 0x07, USB2_CDC_READ, 0x53, 4, 4, 2 },

	// CDC Device Management
	{ 0x09, USB2_CDC_WRITE, 0x00, 1, 65535, 0 },
	{ 0x09, USB2_CDC_READ, 0x01, 0, 65535, 0 },
};

// --

const char *
CDC_Title( U8 subclass )
{
	return ( ( subclass < sizeof( Titles ) / sizeof( Titles[0] ) ) ? Titles[subclass] : NULL );
}

// --

const struct CDCControlRule *
CDC_Rule( U8 subclass, const struct USB2_CDCCommand *command, U32 length )
{
	static const struct CDCControlRule mdlm_read = { 0x0a, USB2_CDC_READ, 0, 0, 65535, 65535 };
	static const struct CDCControlRule mdlm_write = { 0x0a, USB2_CDC_WRITE, 0, 0, 65535, 65535 };

	const struct CDCControlRule *rule;

	U32 index;

	if ( ( subclass == 0x0a ) && ( command->Request >= 0x60 ) && ( command->Request <= 0x7f ) )
	{
		if ( command->Operation == USB2_CDC_READ )
		{
			return ( &mdlm_read );
		}

		if ( command->Operation == USB2_CDC_WRITE )
		{
			return ( &mdlm_write );
		}
	}

	for ( index = 0; index < sizeof( Rules ) / sizeof( Rules[0] ); index++ )
	{
		rule = &Rules[index];

		if ( ( rule->SubClass == subclass ) && ( rule->Operation == command->Operation ) &&
			( rule->Request == command->Request ) && ( length >= rule->Minimum ) &&
			( length <= rule->Maximum ) && ( command->Value <= rule->MaxValue ) )
		{
			return ( rule );
		}
	}

	return ( NULL );
}

// --
