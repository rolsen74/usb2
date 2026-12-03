
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Legacy.h"
#include "ContentSecurity.h"

// --

#define CSI_CHANGE_SETTINGS 0x01

struct CSINotify
{
	struct USB2_Register *Registration;
	struct USB2_EPResource *Input;
	S32 Cancelled;
	S32 Detached;
};

// --

static S32
Available( struct CSINotify *watch )
{
	struct USB2_NotifyMessage *message;

	while( ( message = (PTR) GetMsg( watch->Registration->Stack_MsgPort ) ) )
	{
		watch->Detached |= message->nm_Command == USBNC_Detached;

		ReplyMsg( (PTR) message );
	}

	watch->Cancelled |= ( SetSignal( 0, SIGBREAKF_CTRL_C ) & SIGBREAKF_CTRL_C ) != 0;

	return ( ( ! watch->Detached ) && ( ! watch->Cancelled ) );
}

// --

static S32
ReadPacket( struct CSINotify *watch, U8 *data, U32 requested, U32 timeout )
{
	struct USB2_IORequest *io;

	U32 mask;
	U32 signals;
	S32 error;

	io = watch->Input->IORequests[0];
	mask = watch->Input->MsgPortBit | watch->Registration->Stack_MsgPortBit | SIGBREAKF_CTRL_C;

	if ( ! Available( watch ) )
	{
		return ( -1 );
	}

	io->io_Command = CMD_READ;
	io->io_Data = data;
	io->io_Length = requested;
	io->io_TimeOut = timeout;
	io->io_AllowShortPackets = TRUE;

	SendIO( (PTR) io );

	while( ! CheckIO( (PTR) io ) )
	{
		signals = Wait( mask );
		watch->Cancelled |= ( signals & SIGBREAKF_CTRL_C ) != 0;

		if ( ! Available( watch ) )
		{
			if ( ! CheckIO( (PTR) io ) )
			{
				AbortIO( (PTR) io );
			}

			break;
		}
	}

	error = WaitIO( (PTR) io );

	io->io_Data = NULL;
	watch->Detached |= error == USB2Err_Device_Detached;

	if ( ! Available( watch ) )
	{
		return ( -1 );
	}

	if ( error == USB2Err_Host_Stall )
	{
		USB2_EPRes_Destall( watch->Input );
	}

	if ( ( error ) || ( ! io->io_Actual ) || ( io->io_Actual > requested ) )
	{
		return ( -1 );
	}

	return ( io->io_Actual );
}

// --

static S32
ReadEvent( struct CSINotify *watch, U8 *data, U32 capacity, S32 follow )
{
	U32 limit;
	U32 length;
	U32 received;
	U32 requested;
	S32 actual;

	limit = watch->Input->EndPointMax;
	length = limit < capacity ? limit : capacity;
	received = 0;

	while( received < length )
	{
		requested = length - received;
		requested = requested < limit ? requested : limit;

		actual = ReadPacket( watch, data + received, requested, ( ( follow ) && ( ! received ) ) ? 0 : LEGACY_TIMEOUT );

		if ( actual < 0 )
		{
			return ( FALSE );
		}

		received += actual;
		length = data[0];

		if ( ( length < 3 ) || ( length > capacity ) || ( received > length ) ||
			( ( received < length ) && ( (U32) actual < requested ) ) )
		{
			return ( FALSE );
		}
	}

	return ( TRUE );
}

// --

static S32
ShowEvent( struct CSINotify *watch, U32 number, const struct CSIConfig *csi, const U8 *data, S32 follow )
{
	static const char * const dtcp_events[] = { "get-command", "get-response", "get-data" };

	U32 index;
	U8 method;

	method = 0;

	if ( ! csi->Channels[data[1]] )
	{
		return ( FALSE );
	}

	if ( data[2] == CSI_CHANGE_SETTINGS )
	{
		if ( ( data[0] != 4 ) || ( ! CSI_SupportsMethod( csi, data[1], data[3] ) ) )
		{
			return ( FALSE );
		}

		if ( ( follow ) && ( ! CSI_SetMethod( watch->Registration, number, csi, data[1], data[3] ) ) )
		{
			return ( FALSE );
		}
	}
	else if ( data[2] < 0x80 )
	{
		return ( FALSE );
	}
	else if ( follow )
	{
		if ( ! CSI_GetMethod( watch->Registration, number, csi, data[1], &method ) )
		{
			return ( FALSE );
		}

		if ( ( method == 2 ) && ( ( data[0] != 3 ) || ( data[2] > 0x82 ) ) )
		{
			return ( FALSE );
		}
	}

	printf( "Channel %u, notification %02X", data[1], data[2] );

	for ( index = 3; index < data[0]; index++ )
	{
		printf( " %02X", data[index] );
	}

	if ( ( follow ) && ( data[2] == CSI_CHANGE_SETTINGS ) )
	{
		printf( ", selected method %u", data[3] );
	}
	else if ( method == 2 )
	{
		printf( ", DTCP %s pending", dtcp_events[data[2] - 0x80] );
	}
	else if ( method )
	{
		printf( ", active method %u", method );
	}

	putchar( '\n' );

	return ( TRUE );
}

// --

S32
CSI_Notify( struct USB2_Register *reg, U32 number, const struct CSIConfig *csi, S32 follow, U32 count )
{
	struct CSINotify watch;

	U8 data[255];
	U32 events;
	S32 result;

	memset( &watch, 0, sizeof( watch ) );

	watch.Registration = reg;

	watch.Input = USB2_EPRes_ObtainTags( reg, USB2Tag_EPRes_InterfaceNr, number,
		USB2Tag_EPRes_EPType, EPATT_Type_Interrupt, USB2Tag_EPRes_EPDirection, EPADR_Dir_In, TAG_END );

	if ( ! watch.Input )
	{
		fputs( "No Content Security interrupt endpoint on the active alternate.\n", stderr );

		return ( FALSE );
	}

	events = 0;
	result = ( watch.Input->EndPointMax ) && ( watch.Input->IORequests ) && ( watch.Input->IORequests[0] );

	while( ( result ) && ( ( ! count ) || ( events < count ) ) )
	{
		result = ( ReadEvent( &watch, data, sizeof( data ), follow ) ) &&
			( ShowEvent( &watch, number, csi, data, follow ) );

		result = ( Available( &watch ) ) && ( result );
		events++;
	}

	USB2_EPRes_Release( watch.Input );

	if ( watch.Detached )
	{
		fputs( "Content Security interface detached.\n", stderr );

		return ( FALSE );
	}

	return ( ( result ) || ( ( follow ) && ( watch.Cancelled ) ) );
}

// --
