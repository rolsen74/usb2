/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"

// --

static S32
Audio_ApplyRate( struct AudioUnit *unit, U32 rate )
{
	U32 previous;

	previous = unit->Format.SampleRate;

	if ( ( rate == previous ) && ( unit->RateValid ) )
	{
		return ( TRUE );
	}

	Audio_Read_Stop( unit );

	unit->WritePhase = 0;

	if ( ! Audio_Frequency( unit, rate ) )
	{
		if ( unit->Protocol == AUDIO_PROTOCOL_UAC2 )
		{
			unit->RateValid = ( unit->ActiveAlt ) && ( Audio_ClockRate( unit ) == previous );
		}
		else
		{
			unit->RateValid = Audio_Frequency( unit, previous );
		}

		return ( FALSE );
	}

	unit->Format.SampleRate = rate;
	unit->RatePending = FALSE;
	unit->RateValid = TRUE;

	return ( TRUE );
}

// --

static void
Audio_RateCommand( struct AudioUnit *unit, struct IOStdReq *ioreq )
{
	U32 rate;

	if ( ( ioreq->io_Command == AUDIO_CMD_SET_RATE ) && ( ( unit->ReadActive ) || ( unit->WriteCount ) ) )
	{
		ioreq->io_Error = IOERR_UNITBUSY;

		return;
	}

	if ( ( ! ioreq->io_Data ) || ( ioreq->io_Length != sizeof( rate ) ) )
	{
		ioreq->io_Error = IOERR_BADLENGTH;

		return;
	}

	CopyMem( ioreq->io_Data, & rate, sizeof( rate ) );

	if ( ! Audio_Rate_Valid( unit, rate ) )
	{
		ioreq->io_Error = IOERR_NOCMD;

		return;
	}

	if ( ioreq->io_Command == AUDIO_CMD_CHECK_RATE )
	{
		ioreq->io_Actual = sizeof( rate );

		return;
	}

	if ( ! Audio_ApplyRate( unit, rate ) )
	{
		ioreq->io_Error = IOERR_UNITBUSY;

		return;
	}

	ioreq->io_Actual = sizeof( rate );
}

// --

static void
Audio_PlaybackInfo( struct AudioUnit *unit, struct IOStdReq *ioreq )
{
	struct AudioPlaybackInfo info;

	if ( unit->EndPoint & EPADR_Dir_Mask )
	{
		ioreq->io_Error = IOERR_NOCMD;
	}
	else if ( ! unit->RateValid )
	{
		ioreq->io_Error = IOERR_UNITBUSY;
	}
	else if ( ( ! ioreq->io_Data ) || ( ioreq->io_Length < sizeof( info ) ) )
	{
		ioreq->io_Error = IOERR_BADLENGTH;
	}
	else
	{
		info.Format = unit->Format;
		info.IntervalUS = unit->IntervalUS;
		info.PacketsPerWrite = unit->PacketCount;
		info.MaxQueuedWrites = AUDIO_WRITE_REQUESTS;

		CopyMem( & info, ioreq->io_Data, sizeof( info ) );

		ioreq->io_Actual = sizeof( info );
	}
}

// --

SEC_CODE void
Audio_Begin( struct AudioUnit *unit )
{
	struct IOStdReq *ioreq;
	struct AudioWrite *write;
	struct AudioGainRanges channel_data;

	S32 reset;
	S32 channel_control;
	S32 channel_read;
	S32 native;
	U32 index;
	U32 restore;

	ObtainSemaphore( &unit->Base->Semaphore );

	restore = unit->ReconnectRate;
	unit->ReconnectRate = 0;

	ReleaseSemaphore( &unit->Base->Semaphore );

	if ( ( restore ) && ( Audio_Rate_Valid( unit, restore ) ) )
	{
		Audio_ApplyRate( unit, restore );
	}

	while(( ioreq = (PTR) GetMsg( unit->BeginPort ) ))
	{
		ObtainSemaphore( & unit->Base->Semaphore );

		reset = unit->ResetStream;
		unit->ResetStream = FALSE;
		native = unit->Base->Slots[unit->UnitNr].NativePCM;

		ReleaseSemaphore( & unit->Base->Semaphore );

		if ( reset )
		{
			Audio_Read_Stop( unit );

			Audio_Read_Reply( unit, IOERR_ABORTED );

			Audio_Write_Stop( unit, IOERR_ABORTED );

			unit->IOStarted = FALSE;

			if ( ( ! unit->Stream ) || ( ! unit->RateValid ) || ( unit->AltNr != unit->DefaultAlt ) )
			{
				if ( ! Audio_Configure( unit, unit->Endpoint.DefaultFormat.Encoding, unit->DefaultAlt,
					unit->Endpoint.DefaultFormat.SampleRate ) )
				{
					Audio_Configure( unit, unit->Endpoint.DefaultFormat.Encoding, unit->DefaultAlt, 0 );
				}
			}
		}

		channel_read = ( ioreq->io_Command == AUDIO_CMD_GET_CHANNEL_MUTE ) || ( ioreq->io_Command == AUDIO_CMD_GET_CHANNEL_GAIN ) ||
			( ioreq->io_Command == AUDIO_CMD_GET_CHANNEL_GAIN_RANGES ) || ( ioreq->io_Command == AUDIO_CMD_GET_AUTOMATIC_GAIN ) ||
			( ioreq->io_Command == AUDIO_CMD_GET_INPUT_GAIN ) || ( ioreq->io_Command == AUDIO_CMD_GET_INPUT_GAIN_RANGES );
		channel_control = ( channel_read ) || ( ioreq->io_Command == AUDIO_CMD_SET_CHANNEL_MUTE ) ||
			( ioreq->io_Command == AUDIO_CMD_SET_CHANNEL_GAIN ) || ( ioreq->io_Command == AUDIO_CMD_SET_AUTOMATIC_GAIN ) ||
			( ioreq->io_Command == AUDIO_CMD_SET_INPUT_GAIN );

		if ( ioreq->io_Flags & AUDIO_IO_ABORT )
		{
			ioreq->io_Error = IOERR_ABORTED;
		}
		else if ( ioreq->io_Command == AUDIO_CMD_SET_ENCODING )
		{
			if ( native )
			{
				Audio_SetEncoding( unit, ioreq );
			}
			else
			{
				ioreq->io_Error = IOERR_NOCMD;
			}
		}
		else if ( ioreq->io_Command == AUDIO_CMD_GET_GAIN_RANGES )
		{
			Audio_GainRanges( unit, ioreq );
		}
		else if ( ioreq->io_Command == AUDIO_CMD_GET_CLOCK_RATE )
		{
			Audio_QueryClockRate( unit, ioreq );
		}
		else if ( ! unit->Stream )
		{
			ioreq->io_Error = IOERR_UNITBUSY;
		}
		else if ( ioreq->io_Command == AUDIO_CMD_QUERY )
		{
			if ( ! unit->RateValid )
			{
				ioreq->io_Error = IOERR_UNITBUSY;
			}
			else if ( ( ! ioreq->io_Data ) || ( ioreq->io_Length < sizeof( struct AudioFormat ) ) )
			{
				ioreq->io_Error = IOERR_BADLENGTH;
			}
			else
			{
				CopyMem( & unit->Format, ioreq->io_Data, sizeof( struct AudioFormat ) );
				ioreq->io_Actual = sizeof( struct AudioFormat );
			}
		}
		else if ( ioreq->io_Command == AUDIO_CMD_GET_PLAYBACK_INFO )
		{
			Audio_PlaybackInfo( unit, ioreq );
		}
		else if ( ioreq->io_Command == AUDIO_CMD_GET_CLOCK_VALIDITY )
		{
			Audio_ClockValidity( unit, ioreq );
		}
		else if ( ioreq->io_Command == AUDIO_CMD_QUERY_ENDPOINT )
		{
			if ( ( ! ioreq->io_Data ) || ( ioreq->io_Length < sizeof( unit->Endpoint ) ) )
			{
				ioreq->io_Error = IOERR_BADLENGTH;
			}
			else
			{
				ObtainSemaphore( &unit->Base->Semaphore );

				Audio_CopyEndpoint( unit, ioreq->io_Data );

				ReleaseSemaphore( &unit->Base->Semaphore );

				ioreq->io_Actual = sizeof( unit->Endpoint );
			}
		}
		else if ( ( ioreq->io_Command == AUDIO_CMD_SET_RATE ) || ( ioreq->io_Command == AUDIO_CMD_CHECK_RATE ) )
		{
			Audio_RateCommand( unit, ioreq );
		}
		else if ( ( ioreq->io_Command == AUDIO_CMD_GET_GAIN ) || ( ioreq->io_Command == AUDIO_CMD_SET_GAIN ) )
		{
			Audio_GainCommand( unit, ioreq );
		}
		else if ( channel_control )
		{
			Audio_ChannelControl( unit, ioreq, &channel_data );
		}
		else if ( ( ioreq->io_Command == AUDIO_CMD_GET_MUTE ) || ( ioreq->io_Command == AUDIO_CMD_SET_MUTE ) )
		{
			Audio_MuteCommand( unit, ioreq );
		}
		else if ( ( unit->EndPoint & EPADR_Dir_Mask ) &&
			( ( ioreq->io_Command == CMD_READ ) || ( ioreq->io_Command == AUDIO_CMD_READ_TIMED ) ) )
		{
			if ( ( unit->ReadActive ) || ( ! unit->RateValid ) )
			{
				ioreq->io_Error = IOERR_UNITBUSY;
			}
			else if ( ( ! ioreq->io_Data ) || ( ! ioreq->io_Length ) ||
				( ioreq->io_Length % ( AudioPCM_FrameBytes( & unit->Format ) ) ) )
			{
				ioreq->io_Error = IOERR_BADLENGTH;
			}
			else if ( ( unit->RatePending ) &&
				( ! Audio_Frequency( unit, unit->Format.SampleRate ) ) )
			{
				ioreq->io_Error = AUDIO_ERR_RATE_SETUP;
			}
			else
			{
				unit->ReadActive = ioreq;
				unit->IOStarted = TRUE;
				unit->DataUsed = 0;
				unit->ReadDiscontinuity = FALSE;
				unit->RatePending = FALSE;

				if ( ioreq->io_Command == AUDIO_CMD_READ_TIMED )
				{
					ioreq->io_Offset = 0;
				}
				else
				{
					unit->EmptyBatches = 0;
					unit->EmptyFailedPackets = 0;
				}

				Audio_Read_Buffered( unit );

				Audio_Read_Start( unit );

				continue;
			}
		}
		else if ( ioreq->io_Command == CMD_RESET )
		{
			if ( ( unit->WriteCount ) || ( unit->ReadActive ) )
			{
				ioreq->io_Error = IOERR_UNITBUSY;
			}
			else if ( unit->EndPoint & EPADR_Dir_Mask )
			{
				Audio_Read_Stop( unit );
			}
			else
			{
				unit->WritePhase = 0;
			}
		}
		else if ( ( ! ( unit->EndPoint & EPADR_Dir_Mask ) ) &&
			( ( ioreq->io_Command == CMD_WRITE ) || ( ioreq->io_Command == AUDIO_CMD_QUEUE_WRITE ) ) )
		{
			if ( ( ! unit->RateValid ) || ( unit->WriteCount == AUDIO_WRITE_REQUESTS ) ||
				( ( unit->WriteCount ) && ( ioreq->io_Command == CMD_WRITE ) ) )
			{
				ioreq->io_Error = IOERR_UNITBUSY;
			}
			else if ( ( ! ioreq->io_Data ) || ( ! ioreq->io_Length ) ||
				( ioreq->io_Length % ( AudioPCM_FrameBytes( & unit->Format ) ) ) )
			{
				ioreq->io_Error = IOERR_BADLENGTH;
			}
			else
			{
				index = ( unit->WriteHead + unit->WriteCount ) % AUDIO_WRITE_REQUESTS;
				write = & unit->Writes[index];
				write->Request = ioreq;
				write->Queued = 0;
				write->Done = 0;
				write->Actual = 0;
				write->GapUS = 0;
				unit->IOStarted = TRUE;
				unit->WriteCount++;

				Audio_Write_Start( unit );

				continue;
			}
		}
		else
		{
			ioreq->io_Error = IOERR_NOCMD;
		}

		ObtainSemaphore( & unit->Base->Semaphore );

		if ( ioreq->io_Flags & AUDIO_IO_ABORT )
		{
			ioreq->io_Error = IOERR_ABORTED;

			if ( ( ioreq->io_Command == AUDIO_CMD_GET_GAIN_RANGES ) || ( ioreq->io_Command == AUDIO_CMD_GET_CLOCK_RATE ) ||
				( channel_control ) )
			{
				ioreq->io_Actual = 0;
			}
		}
		else if ( ( channel_read ) && ( ! ioreq->io_Error ) && ( ioreq->io_Actual ) )
		{
			CopyMem( &channel_data, ioreq->io_Data, ioreq->io_Actual );
		}

		ReplyMsg( (PTR) ioreq );

		ReleaseSemaphore( & unit->Base->Semaphore );
	}
}

// --
