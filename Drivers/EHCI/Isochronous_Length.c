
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

SEC_CODE U32
EHCI_Isochronous_Length ( struct USB2_HCDNode *hn, struct RealRequest *req )
{
	struct USBBase *usbbase;
	struct EHCI_ITD *itd;

	U32 word;
	U32 offset;
	U32 total;
	U32 index;
	U32 actual;
	U32 residual;
	U32 split;
	U32 in;
	U32 failed;
#ifndef USB2_QUIET
	U32 shortCount;
	U32 firstShort;
	U32 firstStatus;
	U32 firstSchedule;
	U32 firstCount;
	U32 firstEndpoint;
	U32 current;
	S32 reportShort;
#endif
	S32 published;

	usbbase = hn->hn_USBBase;
	offset = 0;
	total = 0;
	index = 0;
	split = req->req_Function->fkt_Speed == USBSPEED_Full;
	in = req->req_Public.io_Command == CMD_READ;
#ifndef USB2_QUIET
	shortCount = 0;
	firstShort = 0;
	firstStatus = 0;
	firstSchedule = 0;
	firstCount = 0;
	firstEndpoint = 0;
	// Cancellation still needs packet accounting for the caller's partial write.
	reportShort = ( ! in ) && ( req->req_Public.io_Error != IOERR_ABORTED ) &&
		( hn->hn_HCD.EHCI.IsoOutReports < 4 );
#endif
	published = req->req_HCD.EHCI.IsoPublished != NULL;

	for ( itd = req->req_HCD.EHCI.IsoHead; itd; itd = itd->Next )
	{
		actual = 0;

		if ( ! published )
		{
			failed = TRUE;
		}
		else if ( split )
		{
			word = LE_SWAP32( itd->Split.Status );
			residual = ( word >> 16 ) & 0x3ff;
			failed = ( word & ( EHCI_SITD_ACTIVE | EHCI_SITD_ERRORS ) ) || ( residual > itd->Length );

			if ( ! failed )
			{
				actual = itd->Length - residual;
			}

#ifndef USB2_QUIET
			if ( ( reportShort ) && ( actual < itd->Length ) )
			{
				if ( ! shortCount )
				{
					firstShort = index;
					firstStatus = word;
					firstSchedule = LE_SWAP32( itd->Split.Schedule );
					firstCount = LE_SWAP32( itd->Split.Buffer[1] ) & 7;
					firstEndpoint = LE_SWAP32( itd->Split.Endpoint );
				}

				shortCount++;
			}
#endif
		}
		else
		{
			word = LE_SWAP32( itd->Transaction[itd->Microframe] );
			failed = word & ( EHCI_ITD_ACTIVE | EHCI_ITD_ERRORS );

			if ( ! failed )
			{
				actual = in ? MIN( itd->Length, ( word >> 16 ) & 0xfff ) : itd->Length;
			}
		}

		if ( ( in ) && ( actual ) && ( ! itd->DirectDMA ) )
		{
			MEM_COPY( (U8 *) itd + EHCI_ITD_DATA, (U8 *) req->req_Public.io_Data + offset, actual );
		}

		if ( req->req_Public.io_IsoPacketLengths )
		{
			req->req_Public.io_IsoPacketLengths[index] = failed ? USB2_ISO_PACKET_ERROR : actual;
			offset += itd->Length;
		}
		else
		{
			offset += actual;

			if ( failed )
			{
				req->req_Public.io_Error = USB2Err_Host_HostError;
			}
		}

		total += actual;
		index++;

		if ( itd == req->req_HCD.EHCI.IsoPublished )
		{
			published = FALSE;
		}
	}

#ifndef USB2_QUIET
	if ( shortCount )
	{
		hn->hn_HCD.EHCI.IsoOutReports++;

		current = PCI_READLONG( hn->hn_HCD.EHCI.CapLength + EHCI_FRINDEX ) & EHCI_FRINDEX_MASK;

		usbbase->usb_IExec->DebugPrintF(
			"EHCI split OUT: addr %lu ep %lu via hub %lu port %lu, %lu/%lu short, first index %lu, "
			"status $%08lx, mask $%02lx, remaining splits %lu, error %ld, scheduled $%04lx-$%04lx, checked $%04lx\n",
			req->req_Function->fkt_Address, req->req_EndPoint->ep_Number,
			( firstEndpoint >> 16 ) & 0x7f, ( firstEndpoint >> 24 ) & 0x7f, shortCount, index,
			firstShort, firstStatus, firstSchedule, firstCount, (S32) req->req_Public.io_Error,
			req->req_HCD.EHCI.IsoFirstFrame, req->req_HCD.EHCI.IsoLastFrame, current );
	}
#endif

	return ( total );
}

// --
