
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

SEC_CODE static S32
PortReady( const struct USB2_PortStatus *status )
{
	return ( ( status->wPortStatus & PORTSTATF_Enable ) && ( status->wPortStatus & PORTSTATF_Connection ) &&
		( ! ( status->wPortStatus & ( PORTSTATF_Reset | PORTSTATF_SS_LINK_STATE ) ) ) );
}

// --

SEC_CODE enum HUB_AttachResult
HUB__Port_Attach_Super( struct USBBase *usbbase, struct intern *in, U32 port )
{
	struct USB2_PortStatus status;
	struct RealFunctionNode *fn;
	struct HUB_PortWork *work;

	enum HUB_AttachResult result;

	U32 address;
	U32 change;
	U32 clear;
	U32 feature;
	S32 warm;
	S32 err;

	result = HUB_Attach_Retry;
	fn = NULL;
	work = &in->PortWork[port];
	in->ControlDeadline = HUB_Uptime( usbbase ) + 500000;

	err = HUB__Port_Status_Get( usbbase, in, port, &status );

	if ( err )
	{
		goto finished;
	}

	warm = work->WarmRecovery;

	if ( ( warm ) || ( ! PortReady( &status ) ) || ( work->Attempts ) )
	{
		if ( ( ! warm ) && ( ( status.wPortChange & PORTCHGF_Connection ) ||
			( ! ( status.wPortStatus & PORTSTATF_Connection ) ) ) )
		{
			goto check_connection;
		}

		feature = warm ? PORT_BH_RESET : PORT_RESET;
		change = warm ? PORTCHGF_BH_PORT_RESET : PORTCHGF_Reset;
		clear = warm ? PORT_CLR_BH_RESET : PORT_CLR_RESET;

		if ( ( status.wPortChange & change ) && ( HUB__Port_Feature_Clr( usbbase, in, port, clear ) ) )
		{
			goto finished;
		}

		if ( HUB__Port_Feature_Set( usbbase, in, port, feature ) )
		{
			goto finished;
		}

		do
		{
			HUB_DELAY_MS( 10 );

			err = HUB__Port_Status_Get( usbbase, in, port, &status );

			if ( err )
			{
				goto finished;
			}
		}
		while ( ( ! PortReady( &status ) ) || ( ! ( status.wPortChange & change ) ) );

		if ( HUB__Port_Feature_Clr( usbbase, in, port, clear ) )
		{
			goto finished;
		}

		work->WarmRecovery = FALSE;

		if ( status.wPortChange & PORTCHGF_Connection )
		{
			if ( HUB__Port_Feature_Clr( usbbase, in, port, PORT_CLR_CONNECTION ) )
			{
				goto finished;
			}

			HUB_DELAY_MS( 100 );

			if ( ( HUB__Port_Status_Get( usbbase, in, port, &status ) ) || ( ! PortReady( &status ) ) )
			{
				goto finished;
			}
		}
	}

check_connection:
	if ( status.wPortChange & PORTCHGF_Connection )
	{
		result = HUB_Attach_Reconnect;
		goto finished;
	}

	if ( ! ( status.wPortStatus & PORTSTATF_Connection ) )
	{
		result = HUB_Attach_Gone;
		goto finished;
	}

	if ( ! HUB_Can_Enumerate( usbbase, in ) )
	{
		goto finished;
	}

	fn = HUB__Port_Function_Address( usbbase, in, USBSPEED_Super, port, &address );

	if ( ( fn ) && ( address ) )
	{
		in->ControlDeadline = HUB_Uptime( usbbase ) + 1500000;

		if ( HUB__Port_Function_SetAddr( usbbase, in, fn ) )
		{
			in->ControlDeadline = 0;

			if ( HUB__Port_Function_Configure( usbbase, in, fn, port, &status ) )
			{
				return ( HUB_Attach_Complete );
			}
		}
	}

finished:
	in->ControlDeadline = 0;

	if ( fn )
	{
		HUB__Port_Function_Discard( usbbase, in, fn );
	}

	return ( result );
}

// --
