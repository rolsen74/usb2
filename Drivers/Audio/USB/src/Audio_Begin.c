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

	if ( ( rate == previous ) && ( unit->RateValid ) && ( Audio_ClockStreamReady( unit ) ) )
	{
		return ( TRUE );
	}

	Audio_Read_Stop( unit );

	unit->WritePhase = 0;

	if ( ! Audio_Frequency( unit, rate ) )
	{
		if ( AUDIO_CLOCK_ENTITIES( unit ) )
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

	Audio_PrimeStream( unit );

	unit->RateValid = TRUE;

	return ( TRUE );
}

// --

static void
Audio_RateCommand( struct AudioUnit *unit, struct IOStdReq *ioreq )
{
	U32 rate;

	if ( ( ioreq->io_Command == AUDIO_CMD_SET_RATE ) && ( ( unit->ReadActive ) || ( unit->WriteCount ) || ( unit->ImplicitRunning ) ) )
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
	struct AudioMute mute;
	struct AudioClockSelector selector;

	S32 reset;
	S32 service;
	S32 detached;
	S32 channel_control;
	S32 channel_read;
	S32 mute_command;
	S32 mute_read;
	S32 selector_command;
	S32 selector_read;
	S32 native;
	U32 index;
	U32 restore;

	service = TRUE;

	for( ;; )
	{
		ObtainSemaphore( &unit->Base->Semaphore );

		ioreq = (PTR) GetMsg( unit->BeginPort );

		reset = unit->ResetStream;
		unit->ResetStream = FALSE;
		restore = unit->ReconnectRate;
		native = unit->Base->Slots[unit->UnitNr].NativePCM;
		detached = ( ! unit->Base->Slots[unit->UnitNr].Open ) || ( unit->Base->Slots[unit->UnitNr].OpenDetached );

		ReleaseSemaphore( &unit->Base->Semaphore );

		if ( reset )
		{
			Audio_Read_Stop( unit );

			Audio_Read_Reply( unit, IOERR_ABORTED );

			Audio_Write_Stop( unit, IOERR_ABORTED );

			Audio_IdleAlternate( unit );

			unit->ImplicitRunning = FALSE;
			unit->IOStarted = FALSE;
		}

		if ( ( service ) || ( reset ) )
		{
			service = FALSE;

			Audio_ImplicitService( unit );

			if ( unit->ImplicitRunning )
			{
				Audio_Read_Start( unit );
			}
		}

		if ( ! ioreq )
		{
			break;
		}

		if ( ( ! detached ) && ( ! unit->Stream ) && ( ! ( ioreq->io_Flags & AUDIO_IO_ABORT ) ) )
		{
			if ( restore )
			{
				ObtainSemaphore( &unit->Base->Semaphore );

				unit->ReconnectRate = 0;

				ReleaseSemaphore( &unit->Base->Semaphore );

				if ( ! Audio_Configure( unit, unit->Endpoint.DefaultFormat.Encoding, 0, restore ) )
				{
					ObtainSemaphore( &unit->Base->Semaphore );

					unit->Base->Slots[unit->UnitNr].OpenDetached = TRUE;

					ReleaseSemaphore( &unit->Base->Semaphore );

					detached = TRUE;
				}

				restore = 0;
			}
			else
			{
				if ( AUDIO_CLOCK_ENTITIES( unit ) )
				{
					if ( ! Audio_Configure( unit, unit->Endpoint.DefaultFormat.Encoding, unit->DefaultAlt, 0 ) )
					{
						Audio_Configure( unit, unit->Endpoint.DefaultFormat.Encoding, 0, 0 );
					}
				}
				else
				{
					Audio_Configure( unit, unit->Endpoint.DefaultFormat.Encoding, unit->DefaultAlt,
						unit->Endpoint.DefaultFormat.SampleRate );
				}
			}
		}

		selector_read = ( ioreq->io_Command == AUDIO_CMD_GET_CLOCK_SELECTOR );
		selector_command = ( selector_read ) || ( ioreq->io_Command == AUDIO_CMD_SET_CLOCK_SELECTOR );
		mute_read = ( ioreq->io_Command == AUDIO_CMD_GET_MUTE );
		mute_command = ( mute_read ) || ( ioreq->io_Command == AUDIO_CMD_SET_MUTE );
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
		else if ( detached )
		{
			ioreq->io_Error = USB2Err_Device_Detached;
		}
		else if ( ioreq->io_Command == AUDIO_CMD_SET_ENCODING )
		{
			if ( unit->ImplicitRunning )
			{
				ioreq->io_Error = IOERR_UNITBUSY;
			}
			else if ( native )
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
		else if ( ioreq->io_Command == AUDIO_CMD_GET_CHANNEL_LAYOUT )
		{
			if ( ( ! ioreq->io_Data ) || ( ioreq->io_Length < sizeof( unit->Layout ) ) )
			{
				ioreq->io_Error = IOERR_BADLENGTH;
			}
			else
			{
				CopyMem( &unit->Layout, ioreq->io_Data, sizeof( unit->Layout ) );

				ioreq->io_Actual = sizeof( unit->Layout );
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

				Audio_EndpointRates( unit, ioreq->io_Data );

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
		else if ( selector_command )
		{
			Audio_ClockSelector( unit, ioreq, &selector );
		}
		else if ( mute_command )
		{
			Audio_MuteCommand( unit, ioreq, &mute );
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
			else if ( ! Audio_Read_Prepare( unit ) )
			{
				ioreq->io_Error = AUDIO_ERR_RATE_SETUP;
			}
			else
			{
				unit->ReadActive = ioreq;
				unit->IOStarted = TRUE;
				unit->DataUsed = 0;
				unit->ReadDiscontinuity = FALSE;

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
			if ( ( unit->WriteCount ) || ( unit->ReadActive ) || ( unit->ImplicitRunning ) )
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
			else if ( ( ! unit->WriteCount ) && ( ! Audio_ClockStreamReady( unit ) ) )
			{
				ioreq->io_Error = AUDIO_ERR_RATE_SETUP;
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
				( channel_control ) || ( mute_command ) || ( selector_command ) )
			{
				ioreq->io_Actual = 0;
			}
		}
		else if ( ( selector_read ) && ( ! ioreq->io_Error ) )
		{
			CopyMem( &selector, ioreq->io_Data, sizeof( selector ) );
		}
		else if ( ( mute_read ) && ( ! ioreq->io_Error ) )
		{
			CopyMem( &mute, ioreq->io_Data, sizeof( mute ) );
		}
		else if ( ( channel_read ) && ( ! ioreq->io_Error ) && ( ioreq->io_Actual ) )
		{
			CopyMem( &channel_data, ioreq->io_Data, ioreq->io_Actual );
		}

		ReplyMsg( (PTR) ioreq );

		ReleaseSemaphore( & unit->Base->Semaphore );
	}


	Audio_Write_Start( unit );
}

// --
