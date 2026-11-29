
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "SDR.h"

// --

// RTL2832U IDs from Osmocom rtl-sdr; the tuner must still be probed.
static const U32 ReceiverIDs[] = {
	0x04136680, 0x04136f0f, 0x0458707f, 0x0bda2832, 0x0bda2838,
	0x0ccd00a9, 0x0ccd00b3, 0x0ccd00b4, 0x0ccd00b5, 0x0ccd00b7,
	0x0ccd00b8, 0x0ccd00b9, 0x0ccd00c0, 0x0ccd00c6, 0x0ccd00d3,
	0x0ccd00d7, 0x0ccd00e0, 0x15545020, 0x15f40131, 0x15f40133,
	0x185b0620, 0x185b0650, 0x185b0680, 0x1b80d393, 0x1b80d394,
	0x1b80d395, 0x1b80d397, 0x1b80d398, 0x1b80d39d, 0x1b80d3a4,
	0x1b80d3a8, 0x1b80d3af, 0x1b80d3b0, 0x1d191101, 0x1d191102,
	0x1d191103, 0x1d191104, 0x1f4da803, 0x1f4db803, 0x1f4dc803,
	0x1f4dd286, 0x1f4dd803,
};

// --

static S32
MatchReceiver( const struct USB2_Device_Desc *descriptor )
{
	U32 key;
	U32 index;

	key = ( (U32) LE_SWAP16( descriptor->VendorID ) << 16 ) | LE_SWAP16( descriptor->DeviceID );

	for( index = 0; index < sizeof( ReceiverIDs ) / sizeof( ReceiverIDs[0] ); index++ )
	{
		if ( key == ReceiverIDs[index] )
		{
			return ( TRUE );
		}
	}

	return ( FALSE );
}

// --

S32
SDR_FindReceiver( U32 index, struct USB2_Interface *interface, struct USB2_Device_Desc *descriptor )
{
	U32 candidate;

	if ( ( ! interface ) || ( ! descriptor ) )
	{
		return ( FALSE );
	}

	for( candidate = 0; ; candidate++ )
	{
		if ( USB2_Ifc_FindTags( USB2Tag_Find_Class, USBCLASS_Vendor_Specific, USB2Tag_Find_InterfaceNumber, 0,
			USB2Tag_Find_SeeClaimed, TRUE, USB2Tag_Find_Index, candidate, USB2Tag_Find_Copy, interface, TAG_END ) != interface )
		{
			return ( FALSE );
		}

		if ( ( USB2_Attr_Get( interface->FKT_ID, USB2Tag_Attr_DeviceDesc, descriptor, sizeof( *descriptor ) ) == sizeof( *descriptor ) ) &&
			( MatchReceiver( descriptor ) ) )
		{
			if ( ! index )
			{
				return ( TRUE );
			}

			index--;
		}
	}
}

// --
