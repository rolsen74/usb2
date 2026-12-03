
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "usb2_all.h"
#include "EHCI.h"

// --

static SEC_CODE S32
CanResume( U32 status )
{
	return ( ( status & ( EHCI_PS_CCS | EHCI_PS_CSC | EHCI_PS_PE | EHCI_PS_PO | EHCI_PS_PR ) ) ==
		( EHCI_PS_CCS | EHCI_PS_PE ) );
}

// --

SEC_CODE S32
EHCI_Port_Clr_Suspend( struct USB2_HCDNode *hn, U32 port )
{
	struct USBBase *usbbase;

	U32 address;
	U32 status;

	if ( ( ! port ) || ( port > hn->hn_HUB_NumPorts ) )
	{
		return ( USB2Err_Host_HostError );
	}

	usbbase = hn->hn_USBBase;
	address = hn->hn_HCD.EHCI.CapLength + EHCI_PORTSC( port );

	status = PCI_READLONG( address );

	if ( ! CanResume( status ) )
	{
		return ( USB2Err_Device_Detached );
	}

	if ( ! ( status & ( EHCI_PS_SUSP | EHCI_PS_FPR ) ) )
	{
		return ( USB2Err_NoError );
	}

	if ( ! ( status & EHCI_PS_FPR ) )
	{
		HCD_WAIT_MS( hn, 10 );

		status = PCI_READLONG( address );

		if ( ! CanResume( status ) )
		{
			return ( USB2Err_Device_Detached );
		}

		if ( ! ( status & ( EHCI_PS_SUSP | EHCI_PS_FPR ) ) )
		{
			return ( USB2Err_NoError );
		}

		PCI_WRITELONG( address, ( status & ~EHCI_PS_CLEAR ) | EHCI_PS_FPR );
	}

	HCD_WAIT_MS( hn, 20 );

	status = PCI_READLONG( address );

	if ( ! CanResume( status ) )
	{
		return ( USB2Err_Device_Detached );
	}

	if ( PCI_READLONG( hn->hn_HCD.EHCI.CapLength + EHCI_USBSTS ) & EHCI_STS_HCH )
	{
		return ( USB2Err_Host_HostError );
	}

	PCI_WRITELONG( address, status & ~( EHCI_PS_CLEAR | EHCI_PS_FPR ) );

	return ( USB2Err_NoError );
}

// --

SEC_CODE S32
EHCI_Port_Clr_Suspend_Chg( struct USB2_HCDNode *hn, U32 port )
{
	U32 status;

	if ( ( ! port ) || ( port > hn->hn_HUB_NumPorts ) )
	{
		return ( USB2Err_Host_HostError );
	}

	status = PCI_READLONG( hn->hn_HCD.EHCI.CapLength + EHCI_PORTSC( port ) );

	return ( ( status & EHCI_PS_FPR ) ? EHCI_Port_Clr_Suspend( hn, port ) : USB2Err_NoError );
}

// --
