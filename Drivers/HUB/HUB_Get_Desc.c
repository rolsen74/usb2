
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

/*
 * Copyright (c) 1998 The NetBSD Foundation, Inc.
 * All rights reserved.
 *
 * This code is derived from software contributed to The NetBSD Foundation
 * by Lennart Augustsson (lennart@augustsson.net) at
 * Carlstedt Research & Technology.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE NETBSD FOUNDATION, INC. AND CONTRIBUTORS
 * ``AS IS'' AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED
 * TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
 * PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL THE FOUNDATION OR CONTRIBUTORS
 * BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 * CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 * SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 * INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
 * CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
 * ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 */

// --

#include "usb2_all.h"

#include "HUB.h"

// --

SEC_CODE static U32
StatusBitmapBytes( const struct USB2_HUB_Desc *desc, U32 type )
{
	U32 ports;
	U32 bytes;

	ports = desc->NbrPorts;

	if ( ( desc->DescriptorType != type ) || ( ! ports ) )
	{
		return ( 0 );
	}

	if ( type == DSCTYPE_SS_HUB )
	{
		return ( ( desc->Length == 12 && ports <= 15 ) ? 2 : 0 );
	}

	bytes = 1 + ports / 8;

	return ( ( desc->Length >= 7 + 2 * bytes ) ? bytes : 0 );
}

// --

SEC_CODE U32 HUB_GetDesc( struct USBBase *usbbase, struct intern *in )
{
struct RealFunctionNode *fn;
struct USB2_IORequest *ioreq;
struct USB2_SetupData *sd;
struct USB2_HUB_Desc *desc;
U32 dsctype;
U32 request_length;
U32 retval;
U32 max;
U32 cnt;

	retval	= FALSE;
	fn		= in->Function;
	desc	= (PTR) fn->fkt_HUBDescriptor;
	sd		= in->Res_Control->SetupData;
	ioreq	= in->Res_Control->IORequests[0];

	if ( ( fn->fkt_Tier != 0 ) && ( fn->fkt_Speed >= USBSPEED_Super ) &&
		( fn->fkt_HCD->hn_HCDType == HCDTYPE_XHCI ) )
	{
		sd->RequestType = REQTYPE_Write | REQTYPE_Class | REQTYPE_Device;
		sd->RequestCode = REQCODE_Set_Depth;
		sd->Value = LE_SWAP16( fn->fkt_Tier - 1 );
		sd->Index = 0;
		sd->Length = 0;
		ioreq->io_Command = CMD_WRITE;
		ioreq->io_Data = NULL;
		ioreq->io_Length = 0;
		ioreq->io_SetupData = sd;
		ioreq->io_SetupLength = sizeof( struct USB2_SetupData );

		IO_DO( ioreq );

		if ( ioreq->io_Error )
		{
			goto bailout;
		}

		dsctype = DSCTYPE_SS_HUB;
	}
	else
	{
		USBDEBUG( "HUB_GetDesc : Retrieving HUB Descriptor" );
		dsctype = DSCTYPE_HUB;
	}

	// -- Get Descriptor

	cnt = 0;
	max = 3;
	request_length = ( dsctype == DSCTYPE_SS_HUB ) ? 12 : 255;

	while( TRUE )
	{
		// Small, delay for retries
		HUB_DELAY_MS( 25 );

		// Check max retries
		if ( max < cnt++ )
		{
			USBDEBUG( "HUB_GetDesc : Error retriveing HUB Descriptor" );
			goto bailout;
		}

		// The SuperSpeed hub descriptor has a fixed wire length.
		sd->RequestType			= REQTYPE_Read | REQTYPE_Class | REQTYPE_Device;
		sd->RequestCode			= REQCODE_Get_Descriptor;
		sd->Value				= LE_SWAP16( dsctype << 8 );
		sd->Index				= LE_SWAP16( 0 );
		sd->Length				= LE_SWAP16( request_length );

		ioreq->io_Command		= CMD_READ;
		ioreq->io_Data			= fn->fkt_HUBDescriptor;
		ioreq->io_Length		= request_length;
		ioreq->io_SetupData		= sd;
		ioreq->io_SetupLength	= sizeof( struct USB2_SetupData );

		IO_DO(ioreq);

		if ( ( ioreq->io_Error == USB2Err_NoError ) &&
			( ioreq->io_Actual >= ( dsctype == DSCTYPE_SS_HUB ? 12 : 7 ) ) &&
			( desc->Length <= ioreq->io_Actual ) )
		{
			// yay success
			break;
		}

		if ( dsctype == DSCTYPE_SS_HUB )
		{
			continue;
		}

		// Get first 2 bytes .. that is the desc length and type
		sd->RequestType			= REQTYPE_Read | REQTYPE_Class | REQTYPE_Device;
		sd->RequestCode			= REQCODE_Get_Descriptor;
		sd->Value				= LE_SWAP16( dsctype << 8 );
		sd->Index				= LE_SWAP16( 0 );
		sd->Length				= LE_SWAP16( 2 );

		ioreq->io_Command		= CMD_READ;
		ioreq->io_Data			= desc;
		ioreq->io_Length		= 2;
		ioreq->io_SetupData		= sd;
		ioreq->io_SetupLength	= sizeof( struct USB2_SetupData );

		IO_DO(ioreq);

		if ( ( ioreq->io_Error != USB2Err_NoError ) || ( ioreq->io_Actual != 2 ) ||
			( desc->Length < ( dsctype == DSCTYPE_SS_HUB ? 12 : 7 ) ) )
		{
			// fail .. try again
			continue;
		}

		// Now we know the length, get all
		sd->RequestType			= REQTYPE_Read | REQTYPE_Class | REQTYPE_Device;
		sd->RequestCode			= REQCODE_Get_Descriptor;
		sd->Value				= LE_SWAP16( dsctype << 8 );
		sd->Index				= LE_SWAP16( 0 );
		sd->Length				= LE_SWAP16( desc->Length );

		ioreq->io_Command		= CMD_READ;
		ioreq->io_Data			= desc;
		ioreq->io_Length		= desc->Length;
		ioreq->io_SetupData		= sd;
		ioreq->io_SetupLength	= sizeof( struct USB2_SetupData );

		IO_DO(ioreq);

		if ( ( ioreq->io_Error == USB2Err_NoError ) && ( ioreq->io_Actual == ioreq->io_Length ) &&
			( desc->Length == ioreq->io_Length ) )
		{
			// yay success
			break;
		}
	}

	in->StatusBytes = StatusBitmapBytes( desc, dsctype );

	if ( ! in->StatusBytes )
	{
		USBDEBUG( "HUB_GetDesc: invalid hub type $%02lx, descriptor length %lu or port count %lu",
			(U32) desc->DescriptorType, (U32) desc->Length, (U32) desc->NbrPorts );
		goto bailout;
	}

	in->Ports = desc->NbrPorts;

	SEMAPHORE_OBTAIN( &usbbase->usb_LockSemaphore );

	fn->fkt_HubDescriptorReady = TRUE;

	SEMAPHORE_RELEASE( &usbbase->usb_LockSemaphore );

	retval = TRUE;
	USB2_Notify_Function( usbbase, fn, USBNC_Updating );

bailout:

	return( retval );
}

// --
