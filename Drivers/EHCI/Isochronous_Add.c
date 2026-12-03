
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

SEC_CODE void
EHCI_Isochronous_Add ( struct USB2_HCDNode *hn, struct RealRequest *req )
{
	struct USBBase *usbbase;
	struct EHCI_ITD *itd;
	struct EHCI_ITD **link;

	volatile U32 *hardware;
	U32 frame;
	U32 ioc;
	U32 split;
	U32 type;
	U32 slot;
	U32 step;
	U32 distance;
	S32 continuous;

	usbbase = hn->hn_USBBase;
	split = req->req_Function->fkt_Speed == USBSPEED_Full;
	type = split ? EHCI_LINK_SITD : 0;
	slot = req->req_HCD.EHCI.IsoFirstFrame;
	step = ( split ? 8U : 1U ) << ( req->req_EndPoint->ep_Interval - 1 );
	continuous = ( req->req_Public.io_IsoPacketLengths ) && ( req->req_Public.io_IsoFlags & USB2_ISO_CONTINUE );
	req->req_HCD.EHCI.IsoPublished = NULL;

	// Link prepared descriptors into future frame slots without modifying the interrupt QHs.
	for ( itd = req->req_HCD.EHCI.IsoHead; itd; itd = itd->Next, slot += step )
	{
		frame = itd->Frame;
		link = & hn->hn_HCD.EHCI.IsoFrames[frame];
		hardware = & hn->hn_HCD.EHCI.FrameList[frame];

		if ( split )
		{
			ioc = itd->Next ? 0 : EHCI_SITD_IOC;
			itd->Split.Status = LE_SWAP32( EHCI_SITD_ACTIVE | ( itd->Length << 16 ) | ioc );
		}
		else
		{
			// Give split transactions first use of their assigned microframes.
			while ( ( *link ) && ( ( *link )->Hub ) )
			{
				hardware = & ( *link )->Link;
				link = & ( *link )->FrameNext;
			}

			ioc = itd->Next ? 0 : EHCI_ITD_IOC;
			itd->Transaction[itd->Microframe] = LE_SWAP32( EHCI_ITD_ACTIVE | ( itd->Length << 16 ) | ioc | itd->DataOffset );
		}

		itd->Link = *hardware;
		itd->FrameNext = *link;

		if ( continuous )
		{
			usbbase->usb_IExec->Disable();

			distance = ( slot - PCI_READLONG( hn->hn_HCD.EHCI.CapLength + EHCI_FRINDEX ) ) & EHCI_FRINDEX_MASK;

			if ( ( distance < EHCI_ISO_MIN_LEAD ) || ( distance >= hn->hn_HCD.EHCI.FrameList_Size * 8 ) )
			{
				// Removal retires any descriptors published before the missed interval.
				req->req_Public.io_Error = USB2Err_Host_IsoDiscontinuity;

				usbbase->usb_IExec->Enable();

				return;
			}
		}

		*link = itd;

		__asm__ volatile ( "sync" ::: "memory" );

		*hardware = LE_SWAP32( itd->Physical | type );
		hn->hn_HCD.EHCI.IsoScheduled++;
		req->req_HCD.EHCI.IsoPublished = itd;

		if ( continuous )
		{
			usbbase->usb_IExec->Enable();
		}
	}
}

// --
