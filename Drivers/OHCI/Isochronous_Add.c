
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "usb2_all.h"
#include "OHCI.h"

// --

SEC_CODE void
OHCI_Isochronous_Add ( struct USB2_HCDNode *hn, struct RealRequest *req )
{
	struct USBBase *usbbase;
	struct OHCI_ED *head;
	struct OHCI_ED *ed;
	struct OHCI_ITD *itd;

	U32 frame;
	U32 step;
	U32 distance;
	S32 continuous;

	usbbase = hn->hn_USBBase;
	head = hn->hn_HCD.OHCI.Isoc_Head;
	ed = req->req_HCD.OHCI.ED_Header;
	frame = req->req_HCD.OHCI.IsoFirstFrame;
	step = 1U << ( req->req_EndPoint->ep_Interval - 1 );
	continuous = ( req->req_Public.io_IsoPacketLengths ) && ( req->req_Public.io_IsoFlags & USB2_ISO_CONTINUE );
	req->req_HCD.OHCI.IsoPublished = FALSE;

	for ( itd = req->req_HCD.OHCI.IsoHead; itd->Next; itd = itd->Next )
	{
		itd->itd_nextitd = OHCI_Desc32( hn, itd->Next->Physical );
		itd->itd_flags = OHCI_Desc32( hn, OHCI_Desc32( hn, itd->itd_flags ) | ( frame & 0xffff ) );
		frame += step;
	}

	req->req_HCD.OHCI.IsoNextFrame = frame & 0xffff;
	req->req_HCD.OHCI.IsoLastFrame = ( frame - step ) & 0xffff;
	ed->ed_nexted = head->ed_nexted;
	ed->ped_virt_next = head->ped_virt_next;

	if ( continuous )
	{
		usbbase->usb_IExec->Disable();

		distance = ( req->req_HCD.OHCI.IsoFirstFrame - PCI_READLONG( OHCI_FM_NUMBER ) ) & 0xffff;

		if ( ( distance < OHCI_ISO_LEAD ) || ( distance >= 0x8000 ) )
		{
			req->req_Public.io_Error = USB2Err_Host_IsoDiscontinuity;

			usbbase->usb_IExec->Enable();

			return;
		}
	}

	head->ped_virt_next = ed;

	__asm__ volatile ( "sync" ::: "memory" );

	head->ed_nexted = OHCI_Desc32( hn, ed->ped_self_phy );
	req->req_HCD.OHCI.IsoPublished = TRUE;

	if ( continuous )
	{
		usbbase->usb_IExec->Enable();
	}
}

// --
