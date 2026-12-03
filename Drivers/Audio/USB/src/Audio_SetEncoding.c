
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"

// --

SEC_CODE void
Audio_SetEncoding( struct AudioUnit *unit, struct IOStdReq *ioreq )
{
	struct AudioUSBFormat usb_format;

	U32 encoding;
	U32 previous;
	U32 rate;
	U32 preferred;
	U32 options;
	U64 code;
	S32 configured;
	U8 alternate;
	U8 selected;
	S32 usb;

	usb = ioreq->io_Command == AUDIO_CMD_SET_USB_FORMAT;

	if ( ( ! ioreq->io_Data ) || ( ioreq->io_Length != ( usb ? sizeof( usb_format ) : sizeof( encoding ) ) ) )
	{
		ioreq->io_Error = IOERR_BADLENGTH;

		return;
	}

	selected = 0;
	code = 0;
	preferred = ioreq->io_Offset;

	if ( usb )
	{
		CopyMem( ioreq->io_Data, &usb_format, sizeof( usb_format ) );

		if ( ( usb_format.Alternate > 255 ) || ( usb_format.Protocol && usb_format.Protocol != unit->Protocol ) )
		{
			ioreq->io_Error = IOERR_BADADDRESS;

			return;
		}

		encoding = usb_format.Encoding;
		preferred = usb_format.SampleRate;
		selected = usb_format.Alternate;
		code = usb_format.FormatCode;
	}
	else
	{
		CopyMem( ioreq->io_Data, &encoding, sizeof( encoding ) );
	}

	if ( ! Audio_StreamSampleBytes( encoding ) )
	{
		ioreq->io_Error = IOERR_NOCMD;

		return;
	}

	if ( ( unit->IOStarted ) || ( unit->ReadActive ) || ( unit->WriteCount ) )
	{
		ioreq->io_Error = IOERR_UNITBUSY;

		return;
	}

	if ( ( unit->RateValid ) && ( encoding == unit->Format.Encoding ) &&
		( ( ! preferred ) || ( preferred == unit->Format.SampleRate ) ) &&
		( ( ! selected ) || ( selected == unit->AltNr ) ) && ( ( ! code ) || ( code == unit->StreamFormatCode ) ) )
	{
		ioreq->io_Actual = ioreq->io_Length;

		return;
	}

	previous = unit->Format.Encoding;
	alternate = unit->AltNr;
	rate = unit->Format.SampleRate;

	unit->FormatPreference = code;

	options = Audio_EncodingOptions( unit, encoding, selected, preferred );

	if ( ( ! options ) || ( ( usb ) && ( preferred ) && ( ! ( options & AUDIO_ENCODING_AT_PREFERRED_RATE ) ) ) )
	{
		unit->FormatPreference = 0;
		ioreq->io_Error = IOERR_NOCMD;

		return;
	}

	configured = ( ( ( options & AUDIO_ENCODING_AT_PREFERRED_RATE ) && ( Audio_Configure( unit, encoding, selected, preferred, ioreq ) ) ) ||
		( ( ! usb || ! preferred ) && ( options & AUDIO_ENCODING_AT_ANY_RATE ) &&
		  ( Audio_Configure( unit, encoding, selected, 0, ioreq ) ) ) );

	unit->FormatPreference = 0;

	if ( configured )
	{
		ioreq->io_Actual = ioreq->io_Length;

		return;
	}

	if ( ( ! Audio_Configure( unit, previous, alternate, rate, NULL ) ) &&
		( ! Audio_Configure( unit, previous, alternate, 0, NULL ) ) )
	{
		ioreq->io_Error = IOERR_UNITBUSY;

		return;
	}

	ioreq->io_Error = IOERR_NOCMD;
}

// --
