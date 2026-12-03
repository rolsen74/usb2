/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef DEVICES_USB2ISO_H
#define DEVICES_USB2ISO_H

#include <devices/usb2.h>

// Validate the adjacent USB 3.x SuperSpeed isochronous companion descriptor.
static inline U32
USB2_SSIsoCapacity( const U8 *companion, U32 remaining, U32 packet )
{
	U32 capacity;
	U32 burst;
	U32 mult;

	if ( ( remaining < 6 ) || ( companion[0] != 6 ) || ( companion[1] != 0x30 ) ||
		( ! packet ) || ( packet > 1024 ) )
	{
		return ( 0 );
	}

	burst = companion[2];
	mult = companion[3];

	if ( ( burst > 15 ) || ( mult > 2 ) || ( ( burst ) && ( packet != 1024 ) ) ||
		( ( ! burst ) && ( mult ) ) )
	{
		return ( 0 );
	}

	capacity = companion[4] | ( (U32) companion[5] << 8 );

	return ( capacity <= packet * ( burst + 1 ) * ( mult + 1 ) ? capacity : 0 );
}

#endif
