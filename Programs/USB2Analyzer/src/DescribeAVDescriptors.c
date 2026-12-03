
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"
#include "inc/DescriptorFields.h"

// --

static U32
RangeValues( struct DescriptorOutput *out, const U8 *data, U32 length, U32 offset )
{
	return ( Descriptor_List( out, data, length, offset,
		DESC_FIELDS( DESC_LONG( dwValue ) ), ( length - offset ) / 4 ) );
}

// --

static const struct ClassDescriptor AVRanges[] =
{
	{ "AV control range", DESC_FIELDS( DESC_WORD( wRangeType ), DESC_LONG( dwMin ),
		DESC_LONG( dwMax ), DESC_LONG( dwResolution ) ), NULL },
	{ "AV control value list", DESC_FIELDS( DESC_WORD( wRangeType ) ), RangeValues }
};

static const struct ClassDescriptor AVDescriptors[] =
{
	{ "AVControl interface version", DESC_FIELDS( DESC_VERSION( bcdAVFunction ) ), NULL },
	{ "AV terminal", DESC_FIELDS( DESC_WORD( wTerminalType ), DESC_WORD( wEntityID ),
		DESC_WORD( wAssocEntityID ), DESC_WORD( wSourceID ) ), NULL },
	{ "AV unit", DESC_FIELDS( DESC_WORD( wUnitType ), DESC_WORD( wEntityID ),
		DESC_WORD( wSourceID1 ), DESC_WORD( wSourceID2 ) ), NULL },
	{ "AVData entity", DESC_FIELDS( DESC_WORD( wEntityType ), DESC_WORD( wEntityID ),
		DESC_WORD( wClockDomain ), DESC_WORD( wClockDomainID ) ), NULL },
	{ "AVControl property", DESC_FIELDS( DESC_WORD( wControlSelector ), DESC_BITS( wRWN, 2 ) ), NULL },
	{ "AV control ranges", DESC_FIELDS( DESC_WORD( wRangeType ) ), NULL },
	{ "AV bulk video format", DESC_FIELDS( DESC_BITS( bmAttributes, 2 ), DESC_WORD( wChannels ),
		DESC_WORD( wVideoFrameRate ), DESC_WORD( wFrameOrganization ), DESC_WORD( wFrameFormat ),
		DESC_WORD( wVideoSampleFormat ), DESC_WORD( wSubSlotSize ), DESC_WORD( wBitResolution ),
		DESC_WORD( wVideoCompression ) ), NULL },
	{ "AV isochronous video format", DESC_FIELDS( DESC_BITS( bmAttributes, 2 ), DESC_WORD( wChannels ),
		DESC_WORD( wVideoFrameRate ), DESC_WORD( wFrameOrganization ), DESC_WORD( wFrameFormat ),
		DESC_WORD( wVideoSampleFormat ), DESC_WORD( wSubSlotSize ), DESC_WORD( wBitResolution ),
		DESC_WORD( wVideoSIPSize ) ), NULL },
	{ "AV isochronous audio format", DESC_FIELDS( DESC_BITS( bmAttributes, 2 ), DESC_WORD( wChannels ),
		DESC_LONG( dAudioFrameRateMin ), DESC_LONG( dAudioFrameRateMax ), DESC_WORD( wAudioSampleFormat ),
		DESC_WORD( wSubSlotSize ), DESC_WORD( wBitResolution ) ), NULL }
};

// --

const struct ClassDescriptor *
AV_Descriptor( const U8 *interface, const U8 *data, U32 length )
{
	if ( ! ( ( ( interface[6] >= 1 ) && ( interface[6] <= 3 ) && ( interface[7] == 0x10 ) ) ||
		( ( ! interface[6] ) && ( ! interface[7] ) ) ) )
	{
		return ( NULL );
	}

	if ( ( data[1] == 0x26 ) && ( length >= 4 ) && ( ! data[3] ) &&
		( ( data[2] == 1 ) || ( data[2] == 2 ) ) )
	{
		return ( &AVRanges[data[2] - 1] );
	}

	return ( DESC_LOOKUP( AVDescriptors, (U32) data[1] - 0x21 ) );
}

// --
