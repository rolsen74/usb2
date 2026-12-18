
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

static SEC_CODE S32
WaitForReconnectedPort( struct USBBase *usbbase, struct intern *in, U32 port )
{
	struct USB2_PortStatus stat;

	U32 waited;
	U32 stable;

	stable = 0;

	// A disconnect and reconnect can both occur before the hub is polled.
	for ( waited = 0; waited < 500; waited += 25 )
	{
		HUB_DELAY_MS( 25 );

		if ( HUB__Port_Status_Get( usbbase, in, port, & stat ) != USB2Err_NoError )
		{
			return ( FALSE );
		}

		if ( stat.wPortChange & PORTCHGF_Connection )
		{
			in->PortWork[port].AudioHRLRetry = FALSE;

			if ( HUB__Port_Feature_Clr( usbbase, in, port, PORT_CLR_CONNECTION ) != USB2Err_NoError )
			{
				return ( FALSE );
			}

			stable = 0;
		}
		else if ( stat.wPortStatus & PORTSTATF_Connection )
		{
			stable += 25;

			if ( stable >= 100 )
			{
				return ( TRUE );
			}
		}
		else
		{
			stable = 0;
		}
	}

	return ( FALSE );
}

// --

SEC_CODE void
HUB_Queue_Recovery( struct USBBase *usbbase, struct intern *in, U32 port )
{
	struct RealFunctionNode *fn;

	U64 due;

	fn = in->PortFunctions[port];

	if ( ! fn )
	{
		HUB_Queue_Port( usbbase, in, port, FALSE );

		return;
	}

	SEMAPHORE_OBTAIN( &usbbase->usb_LockSemaphore );

	if ( ( ! fn->fkt_Detach ) && ( ! fn->fkt_FreeMe ) && ( ! fn->fkt_PortRecovery ) )
	{
		fn->fkt_PortRecovery = PORT_RECOVERY_REQUESTED;
	}

	SEMAPHORE_RELEASE( &usbbase->usb_LockSemaphore );

	due = HUB_Uptime( usbbase ) + 1;
	in->HousekeepingDue = MIN( in->HousekeepingDue, due );
}

// --

SEC_CODE static S32
PortChange( struct USBBase *usbbase, struct intern *in, U32 port, S32 rescan )
{
struct RealFunctionNode *fn;
struct USB2_HCDNode *hn;
struct USB2_PortStatus stat;

S32 err;
S32 reconnect;
S32 recover;
S32 draining;
S32 super;
S32 fault;
S32 requested;
U32 link;
U32 power;

	// --

	#if 0
	usbbase->usb_IExec->Disable();
	usbbase->usb_IExec->DebugPrintF( "\nHUB : Handle Port Change\n" );
	usbbase->usb_IExec->DebugPrintF( "HUB Tier    : %lu\n", in->Function->fkt_Tier );
	usbbase->usb_IExec->DebugPrintF( "Port        : %lu\n", port );
	usbbase->usb_IExec->Enable();
	#endif

	// --

	#ifdef DO_STABLE

	if (( port == 0 ) || ( port > in->Ports ))
	{
		USBERROR( "HUB__Port_Chg : Illegal Port Number (%lu)", port );
		goto bailout;
	}

	#endif

	// -- Get Status

	USBDEBUG( "HUB__Port_Chg : Handle Port Change for Port %lu", port );

	err = HUB__Port_Status_Get( usbbase, in, port, & stat );

	if ( err != USB2Err_NoError )
	{
		USBERROR( "HUB__Port_Chg : Error reading Port Status (%ld)", err );
		goto bailout;
	}

	USBDEBUG( "Port Stat $%04lx:%04lx", stat.wPortChange, stat.wPortStatus );

	// -- Handle Port Change

	hn = in->Function->fkt_HCD;
	fn = in->PortFunctions[port];
	super = HUB_Port_Is_Super( in, &stat );
	link = HUB_PORT_LINK_STATE( stat.wPortStatus );
	power = super ? PORTSTATF_Power_SS : PORTSTATF_Power;
	fault = ( super ) && ( ( link == HUB_SS_LINK_INACTIVE ) || ( link == HUB_SS_LINK_COMPLIANCE ) ||
		( stat.wPortChange & PORTCHGF_PORT_CONFIG_ERROR ) ||
		( ( fn ) && ( link == HUB_SS_LINK_DISABLED ) ) );

	if ( ( rescan ) && ( in->PortWork[port].RecoveryExhausted ) &&
		( ! ( stat.wPortStatus & PORTSTATF_Connection ) ) && ( link == HUB_SS_LINK_RX_DETECT ) )
	{
		HUB_Queue_Port( usbbase, in, port, FALSE );
	}

	if ( ( fault ) && ( ! in->PortWork[port].RecoveryExhausted ) )
	{
		in->PortWork[port].WarmRecovery = TRUE;

		HUB_Queue_Recovery( usbbase, in, port );
	}
	else if ( ( ! super ) && ( fn ) && ( ! ( stat.wPortStatus & PORTSTATF_Enable ) ) &&
		( stat.wPortStatus & PORTSTATF_Connection ) &&
		( ( rescan ) || ( stat.wPortChange & PORTCHGF_Enable ) ) )
	{
		HUB_Queue_Recovery( usbbase, in, port );
	}

	if ( ( stat.wPortStatus & PORTSTATF_Over_Current ) ||
		( ( stat.wPortChange & PORTCHGF_Over_Current ) && ( ! ( stat.wPortStatus & power ) ) ) ||
		( ( rescan ) && ( ! ( stat.wPortStatus & power ) ) && ( ! in->PortWork[port].PowerGoodDue ) &&
		  ( ! in->PortWork[port].PowerFault ) ) )
	{
		HUB_Queue_Power_Fault( usbbase, in, port );
	}

	SEMAPHORE_OBTAIN( & usbbase->usb_LockSemaphore );

	recover = ( fn ) && ( fn->fkt_PortRecovery == PORT_RECOVERY_READY ) && ( hn->hn_AcceptIO )
		&& ( ! in->Function->fkt_Detach ) && ( fn->fkt_HCDGeneration == hn->hn_Generation ) &&
		( ( ! fn->fkt_PortRecoveryAfter ) || ( HUB_Uptime( usbbase ) >= fn->fkt_PortRecoveryAfter ) );

	requested = ( fn ) && ( fn->fkt_PortRecovery == PORT_RECOVERY_REQUESTED );

	draining = ( fn ) && ( fn->fkt_PortRecovery == PORT_RECOVERY_DRAINING ) &&
		( fn->fkt_HCDGeneration == hn->hn_Generation );

	SEMAPHORE_RELEASE( & usbbase->usb_LockSemaphore );

	if ( ( recover ) || ( stat.wPortChange & PORTCHGF_Connection ) ||
		( ( rescan ) && ( ( fn != NULL ) != ( ( stat.wPortStatus & PORTSTATF_Connection ) != 0 ) ) ) )
	{
		#ifdef DO_INFO
		usbbase->usb_IExec->Disable();
		usbbase->usb_IExec->DebugPrintF( "\nHUB : Clearing Connect Change\n" );
		usbbase->usb_IExec->DebugPrintF( "HUB Tier    : %lu\n", in->Function->fkt_Tier );
		usbbase->usb_IExec->DebugPrintF( "Port        : %ld\n", port );
		usbbase->usb_IExec->Enable();
		#endif

		if ( stat.wPortChange & PORTCHGF_Connection )
		{
			err = HUB__Port_Feature_Clr( usbbase, in, port, PORT_CLR_CONNECTION );

			if ( err != USB2Err_NoError )
			{
				USBERROR( "HUB__Port_Chg : Error clearing Port Connect (%ld)", err );
				goto bailout;
			}
		}

		if ( ( ! recover ) && ( ( draining ) || ( requested ) ) )
		{
			goto other_changes;
		}

		reconnect = ( fn ) && ( stat.wPortStatus & PORTSTATF_Connection ) &&
			( ! HUB_Port_Is_Super( in, &stat ) );

		if ( fn )
		{
#ifndef USB2_QUIET
			usbbase->usb_IExec->DebugPrintF(
				"USB HUB: tier %lu addr %lu port %lu removing addr %lu (%04lx:%04lx), status $%04lx change $%04lx\n",
				in->Function->fkt_Tier, in->Function->fkt_Address, port, fn->fkt_Address,
				(U32) ( fn->fkt_DeviceDescriptor ? LE_SWAP16( fn->fkt_DeviceDescriptor->VendorID ) : 0 ),
				(U32) ( fn->fkt_DeviceDescriptor ? LE_SWAP16( fn->fkt_DeviceDescriptor->DeviceID ) : 0 ),
				(U32) stat.wPortStatus, (U32) stat.wPortChange );
#endif

			HUB__Port_Function_Rem( usbbase, in, port );
		}

		if ( in->PortWork )
		{
			HUB_Queue_Port( usbbase, in, port, TRUE );
		}
		else if ( stat.wPortStatus & PORTSTATF_Connection )
		{
			if ( ( reconnect ) && ( ! WaitForReconnectedPort( usbbase, in, port ) ) )
			{
				usbbase->usb_IExec->DebugPrintF( "USB HUB: tier %lu addr %lu port %lu reconnect did not stabilize\n",
					in->Function->fkt_Tier, in->Function->fkt_Address, port );

				goto bailout;
			}

			#ifdef DO_INFO
			usbbase->usb_IExec->Disable();
			usbbase->usb_IExec->DebugPrintF( "\nHUB : Adding Device\n" );
			usbbase->usb_IExec->DebugPrintF( "HUB Tier    : %lu\n", in->Function->fkt_Tier );
			usbbase->usb_IExec->DebugPrintF( "Port        : %lu\n", port );
			usbbase->usb_IExec->Enable();
			#endif

			if ( ! HUB__Port_Function_Add( usbbase, in, port ) )
			{
				USBERROR( "HUB__Port_Chg : HUB__Port_Function_Add() failed" );

				if ( reconnect )
				{
					usbbase->usb_IExec->DebugPrintF( "USB HUB: tier %lu addr %lu port %lu re-enumeration failed\n",
						in->Function->fkt_Tier, in->Function->fkt_Address, port );
				}
			}
#ifndef USB2_QUIET
			else if ( reconnect )
			{
				usbbase->usb_IExec->DebugPrintF( "USB HUB: tier %lu addr %lu port %lu re-enumerated as addr %lu\n",
					in->Function->fkt_Tier, in->Function->fkt_Address, port, in->PortFunctions[port]->fkt_Address );
			}
#endif
		}
	}

other_changes:
	// -- Handle Port Enable

	if ( stat.wPortChange & PORTCHGF_Enable )
	{
		#ifdef DO_INFO
		usbbase->usb_IExec->Disable();
		usbbase->usb_IExec->DebugPrintF( "\nHUB : Clearing Enable Change\n" );
		usbbase->usb_IExec->DebugPrintF( "HUB Tier    : %lu\n", in->Function->fkt_Tier );
		usbbase->usb_IExec->DebugPrintF( "Port        : %lu\n", port );
		usbbase->usb_IExec->Enable();
		#endif

		err = HUB__Port_Feature_Clr( usbbase, in, port, PORT_CLR_ENABLE );

		if ( err != USB2Err_NoError )
		{
			USBDEBUG( "Error clearing Port Enable (%ld)", err );
			goto bailout;
		}
	}

	// -- Handle Port Suspend

	if ( stat.wPortChange & PORTCHGF_Suspend )
	{
		#ifdef DO_INFO
		usbbase->usb_IExec->Disable();
		usbbase->usb_IExec->DebugPrintF( "\nHUB : Clearing Suspend Change\n" );
		usbbase->usb_IExec->DebugPrintF( "HUB Tier    : %lu\n", in->Function->fkt_Tier );
		usbbase->usb_IExec->DebugPrintF( "Port        : %lu\n", port );
		usbbase->usb_IExec->Enable();
		#endif

		err = HUB__Port_Feature_Clr( usbbase, in, port, PORT_CLR_SUSPEND );

		if ( err != USB2Err_NoError )
		{
			USBDEBUG( "Error clearing Port Suspend (%ld)", err );
			goto bailout;
		}

		HUB_ObservePortResume( usbbase, in, port );
	}

	// -- Handle Port Over Current

	if ( stat.wPortChange & PORTCHGF_Over_Current )
	{
		#ifdef DO_INFO
		usbbase->usb_IExec->Disable();
		usbbase->usb_IExec->DebugPrintF( "\nHUB : Clearing OverCurrent Change\n" );
		usbbase->usb_IExec->DebugPrintF( "HUB Tier    : %lu\n", in->Function->fkt_Tier );
		usbbase->usb_IExec->DebugPrintF( "Port        : %lu\n", port );
		usbbase->usb_IExec->Enable();
		#endif

		err = HUB__Port_Feature_Clr( usbbase, in, port, PORT_CLR_OVER_CURRENT );

		if ( err != USB2Err_NoError )
		{
			USBDEBUG( "Error clearing Port OverCurrent (%ld)", err );
			goto bailout;
		}
	}

	// -- Handle Port Reset

	if ( stat.wPortChange & PORTCHGF_Reset )
	{
		#ifdef DO_INFO
		usbbase->usb_IExec->Disable();
		usbbase->usb_IExec->DebugPrintF( "\nHUB : Clearing Reset Change\n" );
		usbbase->usb_IExec->DebugPrintF( "HUB Tier    : %lu\n", in->Function->fkt_Tier );
		usbbase->usb_IExec->DebugPrintF( "Port        : %lu\n", port );
		usbbase->usb_IExec->Enable();
		#endif

		err = HUB__Port_Feature_Clr( usbbase, in, port, PORT_CLR_RESET );

		if ( err != USB2Err_NoError )
		{
			USBDEBUG( "Error clearing Port Reset (%ld)", err );
			goto bailout;
		}
	}

	if ( HUB_Port_Is_Super( in, &stat ) )
	{
		if ( stat.wPortChange & PORTCHGF_BH_PORT_RESET )
		{
			err = HUB__Port_Feature_Clr( usbbase, in, port, PORT_CLR_BH_RESET );

			if ( err != USB2Err_NoError )
			{
				goto bailout;
			}
		}

		if ( stat.wPortChange & PORTCHGF_PORT_LINK_STATE )
		{
			err = HUB__Port_Feature_Clr( usbbase, in, port, PORT_CLR_LINK_STATE );

			if ( err != USB2Err_NoError )
			{
				goto bailout;
			}

			if ( ! fault )
			{
				HUB_ObservePortResume( usbbase, in, port );
			}
		}

		if ( stat.wPortChange & PORTCHGF_PORT_CONFIG_ERROR )
		{
			err = HUB__Port_Feature_Clr( usbbase, in, port, PORT_CLR_CONFIG_ERROR );

			if ( err != USB2Err_NoError )
			{
				goto bailout;
			}
		}
	}

	// --

bailout:

	return ( err );
}


// --

SEC_CODE void
HUB__Port_Chg( struct USBBase *usbbase, struct intern *in, U32 port )
{
	PortChange( usbbase, in, port, FALSE );
}

// --

SEC_CODE S32
HUB_Rescan_Port( struct USBBase *usbbase, struct intern *in, U32 port )
{
	return ( PortChange( usbbase, in, port, TRUE ) );
}

// --
