/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"
#include <devices/usb2pcm.h>

// --

static S32
Audio_ApplyRate( struct AudioUnit *unit, U32 rate, const struct IOStdReq *ioreq )
{
	U32 previous;

	previous = unit->Format.SampleRate;

	if ( ( rate == previous ) && ( unit->RateValid ) && ( Audio_ClockStreamReady( unit ) ) )
	{
		return ( TRUE );
	}

	Audio_Read_Stop( unit );

	Audio_Feedback_Stop( unit );

	unit->WritePhase = 0;

	if ( ! Audio_Frequency( unit, rate, ioreq ) )
	{
		if ( AUDIO_CLOCK_ENTITIES( unit ) )
		{
			unit->RateValid = ( unit->ActiveAlt ) && ( Audio_ClockRate( unit ) == previous );
		}
		else
		{
			unit->RateValid = Audio_Frequency( unit, previous, NULL );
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

	if ( ( ioreq->io_Command == AUDIO_CMD_SET_RATE ) && ( ( unit->ReadActive ) || ( unit->WriteCount ) || ( unit->RawActive ) || ( unit->ImplicitRunning ) ) )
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

	if ( unit->ClockFault )
	{
		if ( ioreq->io_Command == AUDIO_CMD_CHECK_RATE )
		{
			ioreq->io_Error = AUDIO_ERR_CLOCK_LOST;

			return;
		}

		if ( ( ! rate ) || ( ! Audio_Configure( unit, unit->ClockRecoveryEncoding, unit->ClockRecoveryAlt, rate, ioreq ) ) ||
			( ! Audio_ClockStreamReady( unit ) ) )
		{
			Audio_IdleAlternate( unit );

			ioreq->io_Error = AUDIO_ERR_CLOCK_LOST;

			return;
		}

		unit->ClockFault = FALSE;
		ioreq->io_Actual = sizeof( rate );

		return;
	}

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

	if ( ! Audio_ApplyRate( unit, rate, ioreq ) )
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
		ioreq->io_Offset = AudioPCM_SampleBytes( info.Format.Encoding ) ? AUDIO_PLAYBACK_DEVICE_VOLUME : 0;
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
	S32 uac4_feature;
	S32 uac4_read;
	U32 index;
	U32 restore;
	U16 commit_group;
	U32 serviced;

	service = TRUE;

	for( serviced = 0; serviced < 16; serviced++ )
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
			unit->LastPlaybackVolume = ~0U;
			unit->CommitGroup = 0;
			unit->ClockFault = FALSE;

			Audio_ClockWatchStop( unit, IOERR_ABORTED );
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

		if ( ( ! detached ) && ( ! unit->Stream ) && ( ! ( ioreq->io_Flags & AUDIO_IO_ABORT ) ) &&
			( ioreq->io_Command != AUDIO_CMD_SET_UAC4_COMMIT_GROUP ) &&
			( ioreq->io_Command != AUDIO_CMD_WAIT_CLOCK_EVENT ) && ( ! unit->ClockFault ) )
		{
			if ( restore )
			{
				ObtainSemaphore( &unit->Base->Semaphore );

				unit->ReconnectRate = 0;

				ReleaseSemaphore( &unit->Base->Semaphore );

				if ( ! Audio_Configure( unit, unit->Endpoint.DefaultFormat.Encoding, 0, restore, NULL ) )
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
					if ( ! Audio_Configure( unit, unit->Endpoint.DefaultFormat.Encoding, unit->DefaultAlt, 0, ioreq ) )
					{
						Audio_Configure( unit, unit->Endpoint.DefaultFormat.Encoding, 0, 0, ioreq );
					}
				}
				else
				{
					Audio_Configure( unit, unit->Endpoint.DefaultFormat.Encoding, unit->DefaultAlt,
						unit->Endpoint.DefaultFormat.SampleRate, ioreq );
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
		uac4_feature = ( unit->Protocol == AUDIO_PROTOCOL_UAC4 ) &&
			( ( mute_command ) || ( ioreq->io_Command == AUDIO_CMD_GET_GAIN ) ||
			  ( ioreq->io_Command == AUDIO_CMD_SET_GAIN ) || ( ioreq->io_Command == AUDIO_CMD_GET_GAIN_RANGES ) ||
			  ( ioreq->io_Command == AUDIO_CMD_GET_CHANNEL_GAIN ) || ( ioreq->io_Command == AUDIO_CMD_SET_CHANNEL_GAIN ) ||
			  ( ioreq->io_Command == AUDIO_CMD_GET_CHANNEL_GAIN_RANGES ) ||
			  ( ioreq->io_Command == AUDIO_CMD_GET_CHANNEL_MUTE ) || ( ioreq->io_Command == AUDIO_CMD_SET_CHANNEL_MUTE ) ||
			  ( ioreq->io_Command == AUDIO_CMD_GET_AUTOMATIC_GAIN ) || ( ioreq->io_Command == AUDIO_CMD_SET_AUTOMATIC_GAIN ) );
		uac4_read = ( uac4_feature ) && ( ( mute_read ) || ( channel_read ) ||
			( ioreq->io_Command == AUDIO_CMD_GET_GAIN ) || ( ioreq->io_Command == AUDIO_CMD_GET_GAIN_RANGES ) );

		if ( ioreq->io_Flags & AUDIO_IO_ABORT )
		{
			ioreq->io_Error = IOERR_ABORTED;
		}
		else if ( detached )
		{
			ioreq->io_Error = USB2Err_Device_Detached;
		}
		else if ( uac4_feature )
		{
			Audio_UAC4FeatureCommand( unit, ioreq, &channel_data );
		}
		else if ( ioreq->io_Command == AUDIO_CMD_SET_UAC4_FEATURE_BATCH )
		{
			Audio_UAC4FeatureBatch( unit, ioreq );
		}
		else if ( ioreq->io_Command == AUDIO_CMD_SET_UAC4_COMMIT_GROUP )
		{
			Audio_UAC4SelectCommitGroup( unit, ioreq, &commit_group );
		}
		else if ( ( ioreq->io_Command == AUDIO_CMD_SET_ENCODING ) || ( ioreq->io_Command == AUDIO_CMD_SET_USB_FORMAT ) )
		{
			if ( unit->ClockFault )
			{
				ioreq->io_Error = AUDIO_ERR_CLOCK_LOST;
			}
			else if ( unit->ImplicitRunning )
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
		else if ( ioreq->io_Command == AUDIO_CMD_WAIT_CLOCK_EVENT )
		{
			if ( Audio_ClockWatch( unit, ioreq ) )
			{
				continue;
			}
		}
		else if ( ( unit->ClockFault ) && ( ( ioreq->io_Command == AUDIO_CMD_SET_RATE ) ||
			( ioreq->io_Command == AUDIO_CMD_CHECK_RATE ) ) )
		{
			Audio_RateCommand( unit, ioreq );
		}
		else if ( ( unit->ClockFault ) && ( selector_command ) )
		{
			Audio_ClockSelector( unit, ioreq, &selector );
		}
		else if ( ( unit->ClockFault ) && ( ioreq->io_Command == AUDIO_CMD_GET_CLOCK_VALIDITY ) )
		{
			Audio_ClockValidity( unit, ioreq );
		}
		else if ( ! unit->Stream )
		{
			ioreq->io_Error = unit->ClockFault ? AUDIO_ERR_CLOCK_LOST : IOERR_UNITBUSY;
		}
		else if ( ioreq->io_Command == AUDIO_CMD_USB_PACKETS )
		{
			if ( ! native )
			{
				ioreq->io_Error = IOERR_NOCMD;
			}
			else if ( Audio_RawStart( unit, ioreq ) )
			{
				continue;
			}
		}
		else if ( ( unit->Format.Encoding == AUDIO_ENCODING_USB_PACKETS ) &&
			( ( ioreq->io_Command == CMD_READ ) || ( ioreq->io_Command == CMD_WRITE ) ||
			  ( ioreq->io_Command == AUDIO_CMD_READ_TIMED ) || ( ioreq->io_Command == AUDIO_CMD_QUEUE_WRITE ) ) )
		{
			ioreq->io_Error = IOERR_NOCMD;
		}
		else if ( ioreq->io_Command == AUDIO_CMD_GET_USB_FORMAT )
		{
			Audio_GetUSBFormat( unit, ioreq );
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
				( ioreq->io_Length % ( Audio_StreamFrameBytes( & unit->Format ) ) ) )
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
			if ( ( unit->WriteCount ) || ( unit->ReadActive ) || ( unit->RawActive ) || ( unit->ImplicitRunning ) )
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
				( ioreq->io_Length % ( Audio_StreamFrameBytes( & unit->Format ) ) ) )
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
				( channel_control ) || ( mute_command ) || ( selector_command ) || ( uac4_feature ) ||
				( ioreq->io_Command == AUDIO_CMD_SET_UAC4_COMMIT_GROUP ) ||
				( ioreq->io_Command == AUDIO_CMD_SET_UAC4_FEATURE_BATCH ) ||
				( ( unit->Protocol == AUDIO_PROTOCOL_UAC4 ) && ( ioreq->io_Command == AUDIO_CMD_SET_RATE ) ) )
			{
				ioreq->io_Actual = 0;
			}
		}
		else if ( ( ioreq->io_Command == AUDIO_CMD_SET_UAC4_COMMIT_GROUP ) && ( ! ioreq->io_Error ) )
		{
			unit->CommitGroup = commit_group;
		}
		else if ( ( uac4_read ) && ( ! ioreq->io_Error ) && ( ioreq->io_Actual ) )
		{
			CopyMem( &channel_data, ioreq->io_Data, ioreq->io_Actual );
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


	if ( serviced == 16 )
	{
		Signal( unit->BeginPort->mp_SigTask, 1UL << unit->BeginPort->mp_SigBit );
	}

	Audio_Write_Start( unit );
}

// --
