
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "usb2_all.h"
#include "HUB.h"

// --

SEC_CODE static const U8 *
FindSSPCapability( const struct RealFunctionNode *hub )
{
	const U8 *data;

	U32 available;
	U32 length;

	data = hub->fkt_BOSDescriptor;
	available = hub->fkt_BOSSize;

	if ( ( ! data ) || ( available < 5 ) )
	{
		return ( NULL );
	}

	data += 5;
	available -= 5;

	while ( available >= 3 )
	{
		length = data[0];

		if ( ( length < 3 ) || ( length > available ) )
		{
			break;
		}

		if ( ( data[1] == 0x10 ) && ( data[2] == 0x0a ) &&
			( length >= 16 ) && ( 12 + 4 * ( ( data[4] & 31 ) + 1U ) <= length ) )
		{
			return ( data );
		}

		data += length;
		available -= length;
	}

	return ( NULL );
}

// --

SEC_CODE static U64
SublinkRate( const U8 *capability, U32 id, U32 lanes, S32 transmit )
{
	const U8 *attribute;

	U64 rate;
	U32 count;
	U32 index;
	U32 exponent;

	attribute = capability + 12;
	count = ( capability[4] & 31 ) + 1;

	for ( index = 0; index < count; index++, attribute += 4 )
	{
		if ( ( ( attribute[0] & 15 ) != id ) || ( ( ( attribute[0] & 0x80 ) != 0 ) != transmit ) )
		{
			continue;
		}

		rate = (U32) attribute[2] | ( (U32) attribute[3] << 8 );
		exponent = ( attribute[0] >> 4 ) & 3;

		while ( exponent-- )
		{
			rate *= 1000;
		}

		return ( rate * lanes );
	}

	return ( 0 );
}

// --

SEC_CODE void
HUB__Port_Read_Sublinks( struct USBBase *usbbase, struct intern *in, struct RealFunctionNode *fn, U32 port )
{
	struct USB2_IORequest *ioreq;
	struct USB2_SetupData *setup;

	const U8 *capability;
	U8 reply[8];
	U32 status;
	U32 rx;
	U32 tx;

	capability = FindSSPCapability( in->Function );

	if ( ! capability )
	{
		return;
	}

	ioreq = in->Res_Control->IORequests[0];
	setup = in->Res_Control->SetupData;
	setup->RequestType = REQTYPE_Read | REQTYPE_Class | REQTYPE_Other;
	setup->RequestCode = REQCODE_Get_Status;
	setup->Value = LE_SWAP16( 2 );
	setup->Index = LE_SWAP16( port );
	setup->Length = LE_SWAP16( sizeof( reply ) );
	ioreq->io_Command = CMD_READ;
	ioreq->io_Data = reply;
	ioreq->io_Length = sizeof( reply );
	ioreq->io_SetupData = setup;
	ioreq->io_SetupLength = sizeof( *setup );

	if ( ( HUB_Control_IO( usbbase, in, ioreq ) ) || ( ioreq->io_Actual != sizeof( reply ) ) )
	{
		return;
	}

	status = (U32) reply[0] | ( (U32) reply[1] << 8 );

	if ( ( ( status & ( PORTSTATF_Connection | PORTSTATF_Enable ) ) !=
		( PORTSTATF_Connection | PORTSTATF_Enable ) ) || ( reply[2] & PORTCHGF_Connection ) )
	{
		return;
	}

	rx = reply[4] & 15;
	tx = reply[4] >> 4;
	fn->fkt_SSRxLanes = ( reply[5] & 15 ) + 1;
	fn->fkt_SSTxLanes = ( reply[5] >> 4 ) + 1;
	fn->fkt_SSRxRate = SublinkRate( capability, rx, fn->fkt_SSRxLanes, FALSE );
	fn->fkt_SSTxRate = SublinkRate( capability, tx, fn->fkt_SSTxLanes, TRUE );

	USBDEBUG( "HUB: port %lu negotiated sublink IDs %lu/%lu and %lu/%lu lanes",
		port, rx, tx, (U32) fn->fkt_SSRxLanes, (U32) fn->fkt_SSTxLanes );
}

// --
