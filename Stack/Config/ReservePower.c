
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "usb2_all.h"

// --

SEC_CODE static U32
PortLimit( const struct RealFunctionNode *fn )
{
	const struct RealFunctionNode *parent;

	parent = fn->fkt_Parent;

	if ( ( parent ) && ( parent->fkt_Tier ) && ( ! parent->fkt_SelfPowered ) &&
		( parent->fkt_Speed < USBSPEED_Super ) )
	{
		return ( 100 );
	}

	return ( ( fn->fkt_Speed >= USBSPEED_Super ) ? 900 : 500 );
}

// --

SEC_CODE static U32
HubLoad( struct USBBase *usbbase, const struct RealFunctionNode *hub,
	const struct RealFunctionNode *incoming, U32 requested )
{
	const struct RealFunctionNode *child;
	const struct USB2_Node *node;

	const U8 *descriptor;
	const U8 *removable;
	U32 ports;
	U32 unit;
	U32 used;
	U32 port;
	U32 current;

	used = ( hub == incoming ) ? requested : hub->fkt_ConfigCurrent;
	unit = ( hub->fkt_Speed >= USBSPEED_Super ) ? 150 : 100;
	descriptor = (PTR) hub->fkt_HUBDescriptor;
	ports = 0;
	removable = NULL;

	if ( ( hub->fkt_HubDescriptorReady ) && ( descriptor ) )
	{
		ports = descriptor[2];
		removable = descriptor + ( hub->fkt_Speed >= USBSPEED_Super ? 10 : 7 );
	}

	for ( port = 1; port <= ports; port++ )
	{
		if ( ! ( removable[port / 8] & ( 1U << ( port & 7 ) ) ) )
		{
			used += unit;
		}
	}

	for ( node = Header_Head( &usbbase->usb_Fkt_Header ); node; node = Node_Next( node ) )
	{
		child = node->un_Data;

		if ( ( child->fkt_Parent != hub ) || ( child->fkt_Detach ) )
		{
			continue;
		}

		port = child->fkt_PortNr;

		if ( ( port ) && ( port <= ports ) && ( removable[port / 8] & ( 1U << ( port & 7 ) ) ) )
		{
			// Embedded devices are included in the hub configuration's draw.
			continue;
		}

		current = ( child == incoming ) ? requested : child->fkt_ConfigCurrent;

		if ( ( child->fkt_Class == USBCLASS_HUB ) && ( ! child->fkt_SelfPowered ) )
		{
			current = HubLoad( usbbase, child, incoming, requested );
		}

		if ( ( port ) && ( port <= ports ) )
		{
			// Only charge the excess above this exposed port's default unit load.
			current -= MIN( current, unit );
		}

		used += current;
	}

	return ( used );
}

// --

SEC_CODE S32
USB2_Config_ReservePower( struct USBBase *usbbase, struct RealFunctionNode *fn, U8 max_power )
{
	struct RealFunctionNode *hub;

	U32 requested;
	S32 allowed;

	requested = max_power * ( ( fn->fkt_Speed >= USBSPEED_Super ) ? 8U : 2U );
	allowed = TRUE;

	SEMAPHORE_OBTAIN( &usbbase->usb_Fkt_Semaphore );

	SEMAPHORE_OBTAIN( &usbbase->usb_LockSemaphore );

	if ( ( fn->fkt_Detach ) || ( USB2_Function_UpstreamBlocked( fn ) ) || ( requested > PortLimit( fn ) ) )
	{
		allowed = FALSE;
		goto unlock;
	}

	// Recheck the hub itself once its descriptor supplies the exposed-port count.
	hub = ( fn->fkt_Class == USBCLASS_HUB ) ? fn : fn->fkt_Parent;

	for ( ; ( hub ) && ( hub->fkt_Tier ) && ( ! hub->fkt_SelfPowered ); hub = hub->fkt_Parent )
	{
		if ( HubLoad( usbbase, hub, fn, requested ) > PortLimit( hub ) )
		{
			allowed = FALSE;
			goto unlock;
		}
	}

	fn->fkt_ConfigCurrent = requested;

unlock:
	SEMAPHORE_RELEASE( &usbbase->usb_LockSemaphore );

	SEMAPHORE_RELEASE( &usbbase->usb_Fkt_Semaphore );

	return ( allowed );
}

// --
