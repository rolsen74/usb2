
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/CDC.h"

// --

#define CDC_NOTICE_HEADER_SIZE 8

S32
CDC_NoticeEndpoint( const struct CDCInterface *cdc, U16 *endpoint, S32 interrupt_only, S32 unique )
{
	const U8 *desc;
	U32 offset;
	U32 length;
	U32 count;
	U8 address;
	U8 type;
	S32 candidate;
	S32 selected;

	count = 0;
	address = 0;
	candidate = -1;
	selected = FALSE;

	for ( offset = 0; offset + 2 <= cdc->ConfigSize; offset += length )
	{
		desc = cdc->Config + offset;
		length = desc[0];

		if ( ( length < 2 ) || ( length > cdc->ConfigSize - offset ) )
		{
			return ( -1 );
		}

		if ( desc[1] == DSCTYPE_Interface )
		{
			if ( selected )
			{
				break;
			}

			selected = ( length >= 9 ) && ( desc[2] == cdc->Info.InterfaceNumber ) && ( ! desc[3] );
		}
		else if ( ( selected ) && ( desc[1] == DSCTYPE_EndPoint ) && ( length >= 7 ) && ( desc[2] & EPADR_Dir_Mask ) )
		{
			type = desc[3] & EPATT_Type_Mask;

			if ( ( type != EPATT_Type_Interrupt ) && ( ( interrupt_only ) || ( type != EPATT_Type_Bulk ) ) )
			{
				continue;
			}

			if ( ( ( cdc->Info.SubClass == 0x01 ) || ( cdc->Info.SubClass == 0x03 ) || ( cdc->Info.SubClass == 0x04 ) ||
				( cdc->Info.SubClass == 0x07 ) || ( cdc->Info.SubClass == 0x0a ) ) &&
				( ( desc[2] < 0x81 ) || ( desc[2] > 0x8f ) ||
				( ! ( desc[4] | ( desc[5] & 7 ) ) ) ) )
			{
				continue;
			}

			if ( *endpoint == desc[2] )
			{
				return ( type );
			}

			if ( ( ! *endpoint ) && ( ! unique ) )
			{
				*endpoint = desc[2];

				return ( type );
			}

			address = desc[2];
			candidate = type;
			count++;
		}
	}

	// Avoid consuming vendor data when the notification pipe is ambiguous.
	if ( ( *endpoint ) || ( count != 1 ) )
	{
		return ( -1 );
	}

	*endpoint = address;

	return ( candidate );
}

// --

static S32
ValidNotice( const struct CDCInterface *cdc, const U8 *data, U32 length )
{
	if ( cdc->Info.SubClass == 0x01 )
	{
		if ( ( length != CDC_NOTICE_HEADER_SIZE ) || ( data[3] ) )
		{
			return ( FALSE );
		}

		if ( data[1] == 0x09 )
		{
			return ( ! data[2] );
		}

		return ( ( data[1] == 0x08 ) && ( data[2] <= 1 ) && ( cdc->DirectLineCapabilities & CDC_DIRECT_LINE_AUX ) );
	}

	if ( ( cdc->Info.SubClass == 0x03 ) || ( cdc->Info.SubClass == 0x09 ) )
	{
		return ( ( data[1] == 0x01 ) && ( ! data[2] ) && ( ! data[3] ) && ( length == CDC_NOTICE_HEADER_SIZE ) );
	}

	return ( TRUE );
}

// --

S32
CDC_Notify( struct CDCInterface *cdc, struct CDCRequest *request )
{
	struct USB2_EPResource *resource;
	struct USB2_IORequest *io;

	U8 *data;
	U32 length;
	U16 endpoint;
	S32 type;
	S32 error;
	S32 result;
	S32 telephone;
	S32 isdn;
	S32 atm;

	if ( ( cdc->Info.SubClass != 0x01 ) && ( cdc->Info.SubClass != 0x03 ) &&
		( cdc->Info.SubClass != 0x04 ) &&
		( cdc->Info.SubClass != 0x07 ) && ( cdc->Info.SubClass != 0x09 ) &&
		( cdc->Info.SubClass != 0x0a ) )
	{
		return ( USB2_CDC_UNSUPPORTED );
	}

	telephone = cdc->Info.SubClass == 0x03;
	isdn = cdc->Info.SubClass == 0x04;
	atm = cdc->Info.SubClass == 0x07;

	type = EPATT_Type_Interrupt;
	endpoint = 0;

	if ( request->Command.Operation == USB2_CDC_NOTIFY_ENDPOINT )
	{
		if ( ( cdc->Info.SubClass != 0x01 ) && ( ! telephone ) && ( ! isdn ) && ( ! atm ) )
		{
			return ( USB2_CDC_UNSUPPORTED );
		}

		endpoint = request->Command.Value;

		if ( ( endpoint < 0x81 ) || ( endpoint > 0x8f ) )
		{
			return ( USB2_CDC_BAD_ARGUMENT );
		}
	}

	if ( ( isdn ) || ( cdc->Info.SubClass == 0x0a ) )
	{
		type = CDC_NoticeEndpoint( cdc, &endpoint, ( ! isdn ) || ( ! endpoint ), TRUE );

		if ( ( type < 0 ) && ( isdn ) && ( ! endpoint ) )
		{
			type = CDC_NoticeEndpoint( cdc, &endpoint, FALSE, TRUE );
		}

		if ( type < 0 )
		{
			return ( USB2_CDC_UNSUPPORTED );
		}

		return ( CDC_FramedNotice( cdc, request, endpoint, type, isdn ? 16 : USB2_CDC_MAX_MDLM_NOTICE ) );
	}

	if ( ( cdc->Info.SubClass == 0x01 ) || ( telephone ) || ( atm ) )
	{
		type = CDC_NoticeEndpoint( cdc, &endpoint, ( telephone ) && ( cdc->MaxCommand ), TRUE );

		if ( type < 0 )
		{
			return ( USB2_CDC_UNSUPPORTED );
		}

		if ( atm )
		{
			return ( CDC_FramedNotice( cdc, request, endpoint, type, 16 ) );
		}

		if ( ( telephone ) && ( ! cdc->MaxCommand ) )
		{
			return ( CDC_FramedNotice( cdc, request, endpoint, type, USB2_CDC_MAX_TRANSFER ) );
		}
	}

	if ( cdc->Info.SubClass == 0x09 )
	{
		endpoint = cdc->ManagementEndpoint;
	}

	if ( request->Length < CDC_NOTICE_HEADER_SIZE )
	{
		request->Actual = CDC_NOTICE_HEADER_SIZE;

		return ( USB2_CDC_SHORT_BUFFER );
	}

	resource = cdc->USB->USB2_EPRes_ObtainTags( cdc->Registration, USB2Tag_EPRes_InterfaceNr, cdc->Info.InterfaceNumber,
		USB2Tag_EPRes_EPType, type, USB2Tag_EPRes_EPDirection, EPADR_Dir_In,
		endpoint ? USB2Tag_EPRes_EndPointNr : TAG_IGNORE, endpoint,
		USB2Tag_EPRes_BufferSize, CDC_NOTICE_HEADER_SIZE, USB2Tag_EPRes_AllowShortPackets, TRUE, TAG_END );

	if ( ! resource )
	{
		return ( USB2_CDC_UNSUPPORTED );
	}

	io = resource->IORequests[0];
	data = resource->Buffers[0];
	io->io_Command = CMD_READ;
	io->io_Data = data;
	io->io_Length = CDC_NOTICE_HEADER_SIZE;
	io->io_TimeOut = CDC_TIMEOUT;
	result = USB2_CDC_IO_ERROR;

	error = IExec->DoIO( (PTR) io );

	if ( ( error == USB2Err_Host_Stall ) && ( ( cdc->Info.SubClass == 0x01 ) || ( telephone ) ) )
	{
		cdc->USB->USB2_EPRes_Destall( resource );
	}

	if ( ( ! error ) && ( io->io_Actual >= CDC_NOTICE_HEADER_SIZE ) &&
		( io->io_Actual <= CDC_NOTICE_HEADER_SIZE ) &&
		( data[0] == 0xa1 ) && ( data[4] == cdc->Info.InterfaceNumber ) && ( ! data[5] ) )
	{
		length = CDC_NOTICE_HEADER_SIZE + ( data[6] | ( (U32) data[7] << 8 ) );

		if ( ( length <= io->io_Actual ) && ( ValidNotice( cdc, data, length ) ) )
		{
			request->Actual = length;
			result = USB2_CDC_SHORT_BUFFER;

			if ( length <= request->Length )
			{
				IExec->CopyMem( data, request->Data, length );

				result = USB2_CDC_OK;
			}
		}
	}

	cdc->USB->USB2_EPRes_Release( resource );

	return ( result );
}

// --
