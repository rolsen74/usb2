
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

SEC_CODE void HUB_Handle_Stack( struct USBBase *usbbase, struct intern *in )
{
	struct USB2_NotifyMessage *msg;
	struct USB2_PortPowerRequest *power;

	while ( ( msg = MSGPORT_GETMSG( &in->Register->reg_MsgPort ) ) )
	{
		if ( ( msg->nm_Type == USBNT_Function ) && ( msg->nm_Command == USBNC_Detached ) )
		{
			in->Running = FALSE;
		}
		else if ( ( in->Running ) && ( msg->nm_Type == USBNT_Function ) && ( msg->nm_Command == USBNC_DFUDetach ) &&
			( msg->nm_Message.mn_Length == sizeof( struct USB2_DFUDetachRequest ) ) )
		{
			HUB_DFUDetach( usbbase, in, (PTR) msg );
		}
		else if ( ( msg->nm_Type == USBNT_Function ) && ( msg->nm_Command == USBNC_PortPower ) &&
			( msg->nm_Message.mn_Length == sizeof( struct USB2_PortPowerRequest ) ) )
		{
			power = (PTR) msg;

			if ( in->Running )
			{
				HUB_PortPower( usbbase, in, power );
			}

			SEMAPHORE_OBTAIN( &usbbase->usb_LockSemaphore );

			power->State = power->Function->fkt_PowerState;
			power->Function->fkt_PowerRequest = NULL;

			SEMAPHORE_RELEASE( &usbbase->usb_LockSemaphore );
		}

		MSGPORT_REPLYMSG( msg );
	}
}

// --
