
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
Audio_GetUSBFormat( struct AudioUnit *unit, struct IOStdReq *ioreq )
{
	struct AudioUSBFormat format;

	if ( ( ! ioreq->io_Data ) || ( ioreq->io_Length < sizeof( format ) ) )
	{
		ioreq->io_Error = IOERR_BADLENGTH;

		return;
	}

	if ( ! unit->RateValid )
	{
		ioreq->io_Error = AUDIO_ERR_RATE_SETUP;

		return;
	}

	format.Encoding = unit->Format.Encoding;
	format.SampleRate = unit->Format.SampleRate;
	format.Alternate = unit->AltNr;
	format.Protocol = unit->Protocol;
	format.FormatCode = unit->StreamFormatCode;
	format.ControlWordBytes = unit->ControlBytes;
	format.AuxiliaryProtocols = unit->AuxiliaryProtocols;
	format.SlotBytes = unit->PacketBytes;
	format.IntervalUS = unit->IntervalUS;
	format.MaxPackets = unit->PacketCount;
	format.FeedbackQ16 = unit->FeedbackRate;
	format.StartDelay = unit->LockDelay;
	format.StartDelayUnits = unit->LockDelayUnits;

	CopyMem( &format, ioreq->io_Data, sizeof( format ) );

	ioreq->io_Actual = sizeof( format );
}

// --
