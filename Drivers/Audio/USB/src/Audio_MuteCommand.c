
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
Audio_MuteCommand( struct AudioUnit *unit, struct IOStdReq *ioreq, struct AudioMute *mute )
{
	U32 size;
	S32 read;
	U8 code;
	U8 value;

	ioreq->io_Actual = 0;
	read = ioreq->io_Command == AUDIO_CMD_GET_MUTE;
	size = read ? sizeof( *mute ) : sizeof( value );

	if ( ( ! unit->MuteEntity ) || ( ( ! read ) && ( ! unit->MuteWritable ) ) )
	{
		ioreq->io_Error = IOERR_NOCMD;

		return;
	}

	if ( ( unit->ReadActive ) || ( unit->WriteCount ) || ( unit->RawActive ) )
	{
		ioreq->io_Error = IOERR_UNITBUSY;

		return;
	}

	if ( ( ! ioreq->io_Data ) || ( ioreq->io_Length < size ) )
	{
		ioreq->io_Error = IOERR_BADLENGTH;

		return;
	}

	value = read ? 0 : *(const U8 *) ioreq->io_Data;

	if ( value > 1 )
	{
		ioreq->io_Error = IOERR_BADADDRESS;

		return;
	}

	code = ( ( read ) && ( ( unit->Protocol != AUDIO_PROTOCOL_UAC2 ) && ( unit->Protocol != AUDIO_PROTOCOL_UAC3 ) ) ) ? 0x81 : 0x01;

	if ( ( Audio_EntityControl( unit, unit->MuteInterface, unit->MuteEntity,
		0x0100, code, read, &value, sizeof( value ) ) != sizeof( value ) ) || ( value > 1 ) )
	{
		ioreq->io_Error = AUDIO_ERR_MUTE_CONTROL;

		return;
	}

	if ( read )
	{
		mute->Muted = value;
		mute->Writable = unit->MuteWritable;
	}

	ioreq->io_Actual = size;
}

// --
