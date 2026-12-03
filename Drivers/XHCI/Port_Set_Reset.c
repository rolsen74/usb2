/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "usb2_all.h"
#include "XHCI.h"

// --

SEC_CODE static S32
Reset( struct USB2_HCDNode *hn, U32 port, S32 warm )
{
	struct XHCI_State * state;
	struct USBBase * usbbase;

	U32 status;
	U32 count;
	U32 reset;
	U32 changed;
	U32 reg;

	state = hn->hn_HCD.XHCI.State;
	usbbase = hn->hn_USBBase;

	if ( ( ! port ) || ( port > state->Max_Ports ) || ( ! state->Port[port].Major ) ||
		( warm && state->Port[port].Major != 3 ) )
	{
		return ( USB2Err_Host_HostError );
	}

	reg = state->Operational + XHCI_PORTSC ( port );
	reset = warm ? XHCI_PORT_WARM_RESET : XHCI_PORT_RESET;
	changed = warm ? XHCI_PORT_WRC : XHCI_PORT_PRC;
	status = PCI_READLONG ( reg );

	if ( ( ! warm ) && ( ( ! ( status & XHCI_PORT_CONNECTED ) ) || ( status & XHCI_PORT_CSC ) ) )
	{
		return ( USB2Err_Device_Detached );
	}

	PCI_WRITELONG ( reg, XHCI_PORT_WRITE_SAFE ( status ) | changed );

	PCI_WRITELONG ( reg, XHCI_PORT_WRITE_SAFE ( status ) | reset );

	for ( count = 0; count < 100; count++ )
	{
		HCD_WAIT_MS ( hn, 1 );
		status = PCI_READLONG ( reg );

		if ( ( state->Port[port].Major == 2 ) && ( ( ! ( status & XHCI_PORT_CONNECTED ) ) || ( status & XHCI_PORT_CSC ) ) )
		{
			return ( USB2Err_Device_Detached );
		}

		if ( ( ! ( status & reset ) ) && ( status & changed ) && ( status & XHCI_PORT_ENABLED ) &&
			( status & XHCI_PORT_CONNECTED ) &&
			( ( state->Port[port].Major == 2 ) || ( XHCI_PORT_LINK_STATE ( status ) == 0 ) ) )
		{
			state->Port_Reset_Change[port] = ( reset == XHCI_PORT_RESET );

			return ( USB2Err_NoError );
		}
	}

	return ( USB2Err_Host_Timeout );
}

// --

SEC_CODE S32
XHCI_Port_Set_Reset( struct USB2_HCDNode *hn, U32 port )
{
	return ( Reset( hn, port, FALSE ) );
}

// --

SEC_CODE S32
XHCI_Port_Set_Warm_Reset( struct USB2_HCDNode *hn, U32 port )
{
	return ( Reset( hn, port, TRUE ) );
}

// --
