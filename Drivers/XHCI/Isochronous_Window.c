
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
XHCI_Isochronous_Window( struct USB2_HCDNode *hn, U32 first, U32 last )
{
	struct XHCI_State *state;

	U32 now;
	U32 from;
	U32 to;
	U32 lead;

	state = hn->hn_HCD.XHCI.State;

	now = PCI_READLONG( state->Runtime + XHCI_MFINDEX );

	if ( now == 0xffffffffU )
	{
		return ( FALSE );
	}

	// Reserve a microframe at the start without extending the end of the window.
	lead = state->ISO_Lead_Frames + 1U + ( ( now & 7U ) == 7U );
	from = ( ( first >> 3 ) - ( now >> 3 ) ) & XHCI_ISO_FRAME_MASK;
	to = ( ( last >> 3 ) - ( now >> 3 ) ) & XHCI_ISO_FRAME_MASK;

	return ( ( from >= lead ) && ( to >= from ) && ( to <= XHCI_ISO_FRAME_WINDOW ) );
}

// --
