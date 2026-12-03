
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

SEC_CODE static void
RetryInterrupt( struct USBBase *usbbase, struct intern *in, S32 halted )
{
	U64 now;

	now = HUB_Uptime( usbbase );
	in->ErrorCnt++;

	if ( in->ErrorCnt > 20 )
	{
		usbbase->usb_IExec->DebugPrintF( "USB HUB: port status interrupt recovery exhausted at address %lu\n",
			in->Function->fkt_Address );
		in->Running = FALSE;

		return;
	}

	in->InterruptHalted = halted;
	in->InterruptRetry = now + MIN( in->ErrorCnt, 10 ) * 20000U;

	if ( ! in->RescanDue )
	{
		in->RescanDue = now + 1;
		in->RescanPort = 0;
		in->RescanAttempts = 0;
	}
}

// --

SEC_CODE void
HUB_Interrupt_Tick( struct USBBase *usbbase, struct intern *in, U64 now )
{
	S32 error;

	if ( ( in->InterruptRetry ) && ( now >= in->InterruptRetry ) )
	{
		in->InterruptRetry = 0;

		if ( ( in->InterruptHalted ) && ( ! ENDPOINTRES_DESTALL( in->Res_Interrupt ) ) )
		{
			RetryInterrupt( usbbase, in, TRUE );
		}
		else
		{
			in->InterruptHalted = FALSE;

			HUB_Schedule( usbbase, in );
		}
	}

	if ( ( in->Running ) && ( in->RescanDue ) && ( now >= in->RescanDue ) )
	{
		if ( ! in->RescanPort )
		{
			error = HUB__HUB_Chg( usbbase, in );
		}
		else
		{
			error = HUB_Rescan_Port( usbbase, in, in->RescanPort );
		}

		if ( ( ! error ) || ( ++in->RescanAttempts >= 3 ) )
		{
			in->RescanAttempts = 0;
			in->RescanPort++;
		}

		now = HUB_Uptime( usbbase );
		in->RescanDue = ( in->RescanPort <= in->Ports ) ? now + 10000 : 0;
	}
}

// --

SEC_CODE void
HUB_Handle_Interrupt( struct USBBase *usbbase, struct intern *in )
{
	struct USB2_IORequest *ioreq;

	const U8 *data;
	U32 port;

	ioreq = (PTR) usbbase->usb_IExec->GetMsg( in->Res_Interrupt->MsgPort );

	if ( ( ! ioreq ) || ( ! in->Running ) )
	{
		return;
	}

	if ( ioreq->io_Error == USB2Err_Device_Detached )
	{
		in->Running = FALSE;

		return;
	}

	if ( ( ioreq->io_Error ) || ( ioreq->io_Actual != in->StatusBytes ) )
	{
		USBDEBUG( "HUB: tier %lu address %lu status endpoint error %ld, %lu/%lu bytes",
			in->Function->fkt_Tier, in->Function->fkt_Address, (S32) ioreq->io_Error,
			ioreq->io_Actual, in->StatusBytes );

		RetryInterrupt( usbbase, in, ioreq->io_Error == USB2Err_Host_Stall );

		return;
	}

	in->ErrorCnt = 0;
	data = ioreq->io_Data;

	if ( data[0] & 1 )
	{
		HUB__HUB_Chg( usbbase, in );
	}

	for ( port = 1; port <= in->Ports; port++ )
	{
		if ( data[port / 8] & ( 1U << ( port & 7 ) ) )
		{
			HUB__Port_Chg( usbbase, in, port );
		}
	}

	HUB_Schedule( usbbase, in );
}

// --
