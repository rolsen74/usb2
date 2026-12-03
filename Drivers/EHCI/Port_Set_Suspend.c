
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

SEC_CODE S32
EHCI_Port_Set_Suspend( struct USB2_HCDNode *hn, U32 port )
{
	U32 address;
	U32 status;

	if ( ( ! port ) || ( port > hn->hn_HUB_NumPorts ) )
	{
		return ( USB2Err_Host_HostError );
	}

	address = hn->hn_HCD.EHCI.CapLength + EHCI_PORTSC( port );

	status = PCI_READLONG( address );

	if ( ( status & ( EHCI_PS_CCS | EHCI_PS_CSC | EHCI_PS_PE | EHCI_PS_PO | EHCI_PS_PR | EHCI_PS_FPR ) ) !=
		( EHCI_PS_CCS | EHCI_PS_PE ) )
	{
		return ( USB2Err_Device_Detached );
	}

	PCI_WRITELONG( address, ( status & ~EHCI_PS_CLEAR ) | EHCI_PS_SUSP );

	return ( USB2Err_NoError );
}

// --
