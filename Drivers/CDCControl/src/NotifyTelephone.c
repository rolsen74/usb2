
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/CDC.h"

// --

#define CDC_TELEPHONE_HEADER_SIZE 8
#define CDC_TELEPHONE_CALL_STATE 0x28
#define CDC_TELEPHONE_LINE_STATE 0x23

// --

static S32
ValidHeader( const struct CDCInterface *cdc, const U8 *data, U32 payload )
{
	if ( ( data[0] != 0xa1 ) || ( data[4] != cdc->Info.InterfaceNumber ) || ( data[5] ) )
	{
		return ( FALSE );
	}

	if ( data[1] == CDC_TELEPHONE_LINE_STATE )
	{
		return ( ( cdc->TelephoneStates & 0x20 ) && ( data[2] <= 3 ) && ( ! data[3] ) );
	}

	if ( data[1] != CDC_TELEPHONE_CALL_STATE )
	{
		return ( FALSE );
	}

	switch ( data[2] )
	{
		case 1:
		case 2:
			return ( ! payload );
		case 3:
		case 4:
			return ( payload == 1 );
		case 5:
			return ( ( payload >= 4 ) && ( payload <= 769 ) );
		default:
			return ( FALSE );
	}
}

// --

static S32
ValidCallerID( const U8 *data, U32 length )
{
	U32 field;
	U32 offset;

	// Ring pattern followed by the length-prefixed time, number and name.
	offset = CDC_TELEPHONE_HEADER_SIZE + 1;

	for ( field = 0; field < 3; field++ )
	{
		if ( offset >= length )
		{
			return ( FALSE );
		}

		offset += 1 + data[offset];
	}

	return ( offset == length );
}

// --

static S32
ReadNotice( struct CDCInterface *cdc, struct USB2_EPResource *resource, struct CDCTelephoneNotice *notice )
{
	struct USB2_IORequest *io;

	U8 *data;
	U32 actual;
	U32 packet;
	U32 length;
	U32 payload;
	S32 error;
	S32 leading_zlp;

	io = resource->IORequests[0];
	packet = resource->EndPointMax;
	data = notice->Data;
	length = notice->Size;
	actual = notice->Received;
	leading_zlp = FALSE;
	notice->Received = 0;
	notice->Size = 0;

	if ( ( ! packet ) || ( packet > resource->BufferSize ) )
	{
		return ( USB2_CDC_IO_ERROR );
	}

	io->io_Command = CMD_READ;
	io->io_Data = resource->Buffers[0];
	io->io_Length = packet;
	io->io_TimeOut = CDC_TIMEOUT;

	// Read one packet at a time until the declared notice length is present.
	while ( ! CDC_CheckStop( cdc ) )
	{
		error = IExec->DoIO( (PTR) io );

		if ( error == USB2Err_Host_Stall )
		{
			cdc->USB->USB2_EPRes_Destall( resource );
		}

		if ( error == USB2Err_Host_Timeout )
		{
			// A NAK timeout can leave the rest of the notice pending on this pipe.
			notice->Received = actual;
			notice->Size = length;
			break;
		}

		if ( ( error ) || ( io->io_Actual > packet ) || ( io->io_Actual > USB2_CDC_MAX_TRANSFER - actual ) )
		{
			break;
		}

		// An exact packet multiple may leave a terminating ZLP on the pipe.
		if ( ( ! actual ) && ( ! io->io_Actual ) && ( ! leading_zlp ) )
		{
			leading_zlp = TRUE;
			continue;
		}

		IExec->CopyMem( io->io_Data, data + actual, io->io_Actual );

		actual += io->io_Actual;

		if ( ( ! length ) && ( actual >= CDC_TELEPHONE_HEADER_SIZE ) )
		{
			payload = data[6] | ( (U32) data[7] << 8 );
			length = CDC_TELEPHONE_HEADER_SIZE + payload;

			if ( ( length > USB2_CDC_MAX_TRANSFER ) || ( ! ValidHeader( cdc, data, payload ) ) )
			{
				break;
			}
		}

		if ( ( length ) && ( actual >= length ) )
		{
			if ( ( actual != length ) || ( ( data[1] == CDC_TELEPHONE_CALL_STATE ) &&
				( data[2] == 5 ) && ( ! ValidCallerID( data, length ) ) ) )
			{
				break;
			}

			notice->Received = actual;
			notice->Size = length;

			return ( USB2_CDC_OK );
		}

		if ( io->io_Actual < packet )
		{
			break;
		}
	}

	return ( USB2_CDC_IO_ERROR );
}

// --

S32
CDC_PSTNTelephoneNotice( struct CDCInterface *cdc, struct CDCRequest *request, U16 endpoint, S32 type )
{
	struct USB2_EPResource *resource;
	struct CDCTelephoneNotice *notice;

	S32 result;

	notice = &cdc->TelephoneNotices[EPADR_Dir_Number( endpoint )];

	if ( ( ! notice->Size ) || ( notice->Received < notice->Size ) )
	{
		resource = cdc->USB->USB2_EPRes_ObtainTags( cdc->Registration, USB2Tag_EPRes_InterfaceNr, cdc->Info.InterfaceNumber,
			USB2Tag_EPRes_EPType, type, USB2Tag_EPRes_EPDirection, EPADR_Dir_In, USB2Tag_EPRes_EndPointNr, endpoint,
			USB2Tag_EPRes_BufferSize, USB2Val_BufferSize_MaxPacketSize, USB2Tag_EPRes_AllowShortPackets, TRUE, TAG_END );

		if ( ! resource )
		{
			return ( USB2_CDC_UNSUPPORTED );
		}

		if ( ! notice->Data )
		{
			notice->Data = IExec->AllocVecTags( USB2_CDC_MAX_TRANSFER, TAG_END );
		}

		result = USB2_CDC_NO_MEMORY;

		if ( notice->Data )
		{
			result = ReadNotice( cdc, resource, notice );
		}

		cdc->USB->USB2_EPRes_Release( resource );

		if ( result )
		{
			if ( ( notice->Data ) && ( ! notice->Received ) )
			{
				IExec->FreeVec( notice->Data );

				notice->Data = NULL;
			}

			return ( result );
		}
	}

	request->Actual = notice->Size;

	if ( request->Length < request->Actual )
	{
		return ( USB2_CDC_SHORT_BUFFER );
	}

	IExec->CopyMem( notice->Data, request->Data, request->Actual );

	IExec->FreeVec( notice->Data );

	notice->Data = NULL;
	notice->Size = 0;
	notice->Received = 0;

	return ( USB2_CDC_OK );
}

// --
