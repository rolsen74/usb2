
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

SEC_CODE S32
XHCI_Port_Set_Link_State( struct USB2_HCDNode *hn, U32 port, U32 link )
{
	struct USBBase *usbbase;
	struct XHCI_State *state;

	U32 address;
	U32 status;
	U32 current;
	U32 count;

	usbbase = hn->hn_USBBase;
	state = hn->hn_HCD.XHCI.State;

	if ( ( ! port ) || ( port > state->Max_Ports ) || ( ! state->Port[port].Major ) ||
		( ( link != 0 ) && ( link != 3 ) ) )
	{
		return ( USB2Err_Host_Stall );
	}

	address = state->Operational + XHCI_PORTSC( port );

	status = PCI_READLONG( address );

	if ( ( ! ( status & XHCI_PORT_CONNECTED ) ) || ( ! ( status & XHCI_PORT_ENABLED ) ) ||
		( status & ( XHCI_PORT_RESET | XHCI_PORT_CSC ) ) )
	{
		return ( USB2Err_Device_Detached );
	}

	current = XHCI_PORT_LINK_STATE( status );

	if ( current == link )
	{
		return ( USB2Err_NoError );
	}

	if ( ( ( link == 3 ) && ( current > 2 ) ) ||
		( ( ! link ) && ( current != 3 ) && ( ( state->Port[port].Major != 2 ) || ( current != 15 ) ) ) )
	{
		return ( USB2Err_Host_Stall );
	}

	if ( ( state->Port[port].Major == 2 ) && ( ! link ) )
	{
		if ( current != 15 )
		{
			PCI_WRITELONG( address, ( XHCI_PORT_WRITE_SAFE( status ) & ~XHCI_PORT_LINK_MASK ) |
				XHCI_PORT_LINK_WRITE | ( 15U << 5 ) );
		}

		// USB 2.0 host-initiated resume drives the resume state for at least 20 ms.
		HCD_WAIT_MS( hn, 20 );

		status = PCI_READLONG( address );

		if ( ( ! ( status & XHCI_PORT_CONNECTED ) ) || ( status & XHCI_PORT_CSC ) )
		{
			return ( USB2Err_Device_Detached );
		}
	}

	PCI_WRITELONG( address, ( XHCI_PORT_WRITE_SAFE( status ) & ~XHCI_PORT_LINK_MASK ) |
		XHCI_PORT_LINK_WRITE | ( link << 5 ) );

	for ( count = 0; count < 100; count++ )
	{
		HCD_WAIT_MS( hn, 1 );

		status = PCI_READLONG( address );

		if ( ( ! ( status & XHCI_PORT_CONNECTED ) ) || ( status & XHCI_PORT_CSC ) )
		{
			return ( USB2Err_Device_Detached );
		}

		if ( XHCI_PORT_LINK_STATE( status ) == link )
		{
			return ( USB2Err_NoError );
		}
	}

	return ( USB2Err_Host_Timeout );
}

// --

SEC_CODE S32
XHCI_Port_Set_Suspend( struct USB2_HCDNode *hn, U32 port )
{
	return ( XHCI_Port_Set_Link_State( hn, port, 3 ) );
}

// --

SEC_CODE S32
XHCI_Port_Clr_Suspend( struct USB2_HCDNode *hn, U32 port )
{
	return ( XHCI_Port_Set_Link_State( hn, port, 0 ) );
}

// --

SEC_CODE S32
XHCI_Port_Clr_Suspend_Chg( struct USB2_HCDNode *hn, U32 port )
{
	struct XHCI_State *state;

	U32 status;
	S32 error;

	state = hn->hn_HCD.XHCI.State;

	if ( ( ! port ) || ( port > state->Max_Ports ) || ( state->Port[port].Major != 2 ) )
	{
		return ( USB2Err_Host_Stall );
	}

	status = PCI_READLONG( state->Operational + XHCI_PORTSC( port ) );

	if ( XHCI_PORT_LINK_STATE( status ) == 15 )
	{
		error = XHCI_Port_Set_Link_State( hn, port, 0 );

		if ( error )
		{
			return ( error );
		}
	}

	return ( XHCI_Port_Clr_Super_Change( hn, port, PORT_CLR_LINK_STATE ) );
}

// --
