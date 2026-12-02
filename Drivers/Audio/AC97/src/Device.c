
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "AC97.h"

// --

static const struct AudioEndpoint Output =
{
	.Direction = AUDIO_ENDPOINT_OUTPUT,
	.Transport = AUDIO_TRANSPORT_PCI,
	.Flags = AUDIO_ENDPOINT_ENCODING_BIT( AUDIO_ENCODING_PCM_S16LE ),
	.LegacyUnit = AUDIO_UNIT_PCI,
	.DefaultFormat = {
		.Encoding = AUDIO_ENCODING_PCM_S16LE,
		.SampleRate = AC97_RATE,
		.Channels = 2,
		.BitsPerSample = 16,
		.PacketBytes = AC97_BLOCK_BYTES,
		.VendorID = AC97_VENDOR,
		.DeviceID = AC97_PRODUCT,
	},
	.RateCount = 1,
	.MinimumRate = AC97_RATE,
	.MaximumRate = AC97_RATE,
	.Rates = { AC97_RATE },
	.ID = AC97_ID,
	.Name = AC97_TITLE,
};

// --

static BOOL
MatchesOutput( struct IORequest *request, U32 unit )
{
	const struct AudioEndpointRequest *endpoint;

	U32 index;

	if ( ( unit == AUDIO_UNIT_PCI ) || ( unit == AUDIO_UNIT_FIRST_OUTPUT ) )
	{
		return ( TRUE );
	}

	if ( ( unit != AUDIO_UNIT_ENDPOINT ) || ( request->io_Message.mn_Length < sizeof( *endpoint ) ) )
	{
		return ( FALSE );
	}

	endpoint = (PTR) request;

	if ( ( endpoint->Version != AUDIO_ENDPOINT_VERSION ) || ( endpoint->Direction != AUDIO_ENDPOINT_OUTPUT ) )
	{
		return ( FALSE );
	}

	for( index = 0; index < sizeof( AC97_ID ); index++ )
	{
		if ( endpoint->ID[index] != AC97_ID[index] )
		{
			return ( FALSE );
		}
	}

	return ( TRUE );
}

// --

void
AC97_DeviceOpen( struct DeviceManagerInterface *self, struct IORequest *request, U32 unit, U32 flags )
{
	struct AC97Base *base;

	base = (PTR) self->Data.LibBase;
	request->io_Error = IOERR_OPENFAIL;

	if ( ( flags & ~( AUDIO_OPEN_NO_RECONNECT | AUDIO_OPEN_NATIVE_PCM ) ) || ( ! MatchesOutput( request, unit ) ) )
	{
		return;
	}

	base->Exec->ObtainSemaphore( &base->Lock );

	if ( base->InUse )
	{
		request->io_Error = IOERR_UNITBUSY;
	}
	else if ( ! base->Fault )
	{
		base->InUse = TRUE;
		request->io_Error = 0;
		request->io_Unit = (PTR) base;
	}

	base->Exec->ReleaseSemaphore( &base->Lock );
}

// --

PTR
AC97_DeviceClose( struct DeviceManagerInterface *self, struct IORequest *request )
{
	struct AC97Base *base;

	base = (PTR) self->Data.LibBase;

	base->Exec->ObtainSemaphore( &base->Lock );

	if ( base->InUse )
	{
		AC97_Stop( base, IOERR_ABORTED );

		base->InUse = FALSE;
	}

	request->io_Unit = NULL;

	base->Exec->ReleaseSemaphore( &base->Lock );

	return ( NULL );
}

// --

static void
CopyResult( struct AC97Base *base, struct IOStdReq *request, const void *value, U32 length )
{
	request->io_Actual = length;

	if ( ( ! request->io_Data ) || ( request->io_Length < length ) )
	{
		request->io_Error = IOERR_BADLENGTH;

		return;
	}

	base->Exec->CopyMem( value, request->io_Data, length );
}

// --

static void
Endpoint( struct AC97Base *base, struct IOStdReq *request )
{
	struct AudioEndpoint endpoint;

	base->Exec->CopyMem( &Output, &endpoint, sizeof( endpoint ) );

	if ( ( request->io_Command == AUDIO_CMD_ENUM_ENDPOINTS ) && ( request->io_Offset == AUDIO_ENDPOINT_VERSION ) )
	{
		endpoint.Flags = 0;
	}

	if ( base->InUse )
	{
		endpoint.Flags |= AUDIO_ENDPOINT_BUSY;
	}

	CopyResult( base, request, &endpoint, sizeof( endpoint ) );
}

// --

static void
Control( struct AC97Base *base, struct IOStdReq *request )
{
	struct AudioPlaybackInfo info;

	U32 value;

	switch ( request->io_Command )
	{
		case CMD_RESET:
			if ( base->Count )
			{
				request->io_Error = IOERR_UNITBUSY;
			}
			else
			{
				AC97_Stop( base, IOERR_ABORTED );

				if ( base->Fault )
				{
					request->io_Error = AUDIO_ERR_SHORT_WRITE;
				}
			}
			break;

		case AUDIO_CMD_QUERY_ENDPOINT:
			Endpoint( base, request );
			break;

		case AUDIO_CMD_QUERY:
			CopyResult( base, request, &Output.DefaultFormat, sizeof( Output.DefaultFormat ) );
			break;

		case AUDIO_CMD_GET_PLAYBACK_INFO:
			info.Format = Output.DefaultFormat;
			info.IntervalUS = AC97_BATCH_US;
			info.PacketsPerWrite = 1;
			info.MaxQueuedWrites = AUDIO_MAX_QUEUED_WRITES;

			CopyResult( base, request, &info, sizeof( info ) );
			break;

		case AUDIO_CMD_CHECK_RATE:
		case AUDIO_CMD_SET_RATE:
		case AUDIO_CMD_SET_ENCODING:
			if ( ( ! request->io_Data ) || ( request->io_Length < sizeof( value ) ) )
			{
				request->io_Error = IOERR_BADLENGTH;

				break;
			}

			base->Exec->CopyMem( request->io_Data, &value, sizeof( value ) );

			if ( request->io_Command == AUDIO_CMD_SET_ENCODING )
			{
				if ( value != AUDIO_ENCODING_PCM_S16LE )
				{
					request->io_Error = IOERR_NOCMD;

					break;
				}

				value = request->io_Offset ? request->io_Offset : AC97_RATE;
			}

			if ( value != AC97_RATE )
			{
				request->io_Error = AUDIO_ERR_RATE_SETUP;
			}
			else
			{
				request->io_Actual = sizeof( value );
			}
			break;

		default:
			request->io_Error = IOERR_NOCMD;
			break;
	}
}

// --

void
AC97_BeginIO( struct DeviceManagerInterface *self, struct IORequest *ioreq )
{
	struct AC97Base *base;
	struct IOStdReq *request;

	BOOL queued;

	base = (PTR) self->Data.LibBase;
	request = (PTR) ioreq;
	queued = FALSE;
	request->io_Actual = 0;
	request->io_Error = 0;

	base->Exec->ObtainSemaphore( &base->Lock );

	if ( request->io_Command == AUDIO_CMD_ENUM_ENDPOINTS )
	{
		if ( ( request->io_Offset == AUDIO_ENDPOINT_VERSION ) || ( request->io_Offset == AUDIO_ENDPOINT_NATIVE_VERSION ) )
		{
			if ( ! base->Fault )
			{
				Endpoint( base, request );
			}
		}
		else
		{
			request->io_Error = IOERR_NOCMD;
		}
	}
	else if ( ( ! base->InUse ) || ( base->Fault ) )
	{
		request->io_Error = IOERR_OPENFAIL;
	}
	else if ( ( request->io_Command == CMD_WRITE ) || ( request->io_Command == AUDIO_CMD_QUEUE_WRITE ) )
	{
		queued = AC97_Queue( base, request );
	}
	else
	{
		Control( base, request );
	}

	if ( ( ! queued ) && ( ! ( request->io_Flags & IOF_QUICK ) ) )
	{
		base->Exec->ReplyMsg( &ioreq->io_Message );
	}

	base->Exec->ReleaseSemaphore( &base->Lock );
}

// --

void
AC97_AbortIO( struct DeviceManagerInterface *self, struct IORequest *request )
{
	struct AC97Base *base;

	U32 index;
	U32 slot;

	base = (PTR) self->Data.LibBase;

	base->Exec->ObtainSemaphore( &base->Lock );

	for( index = 0; index < base->Count; index++ )
	{
		slot = ( base->Head + index ) % AC97_BUFFER_SLOTS;

		if ( base->Writes[slot].Request == (PTR) request )
		{
			// Stop the DMA engine before releasing any client buffers.
			AC97_Stop( base, IOERR_ABORTED );

			break;
		}
	}

	base->Exec->ReleaseSemaphore( &base->Lock );
}

// --
