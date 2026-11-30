
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/CDC.h"

// --

#define CDC_COUNTRY_SETTING 2

// --

static U8
TelephoneMaster( const struct CDCInterface *cdc )
{
	const U8 *desc;
	U32 offset;
	U32 length;
	U32 member;
	U8 master;
	S32 control;

	control = FALSE;
	master = 0;

	for ( offset = 0; offset + 2 <= cdc->ConfigSize; offset += length )
	{
		desc = cdc->Config + offset;
		length = desc[0];

		if ( ( length < 2 ) || ( length > cdc->ConfigSize - offset ) )
		{
			break;
		}

		if ( desc[1] == DSCTYPE_Interface )
		{
			control = ( length >= 9 ) && ( ! desc[3] ) && ( desc[5] == USBCLASS_CDC_Control ) &&
				( desc[6] == 3 ) && ( desc[7] == cdc->Info.Protocol );

			if ( control )
			{
				master = desc[2];
			}
		}
		else if ( ( control ) && ( length >= 5 ) && ( desc[1] == 0x24 ) && ( desc[2] == 6 ) && ( desc[3] == master ) )
		{
			for ( member = 4; member < length; member++ )
			{
				if ( desc[member] == cdc->Info.InterfaceNumber )
				{
					return ( master );
				}
			}
		}
	}

	return ( cdc->Info.InterfaceNumber );
}

// --

void
CDC_LoadTelephone( struct CDCInterface *cdc )
{
	const U8 *desc;
	U8 master;

	desc = CDC_FindFunctional( cdc, 0x18, 7 );

	if ( ( desc ) && ( desc[0] == 7 ) )
	{
		cdc->MaxCommand = desc[5] | ( (U16) desc[6] << 8 );

		return;
	}

	desc = CDC_FindFunctional( cdc, 0x04, 5 );

	if ( ( desc ) && ( desc[0] == 5 ) )
	{
		cdc->TelephoneRingers = desc[4];
	}

	desc = CDC_FindFunctional( cdc, 0x08, 4 );

	if ( ( desc ) && ( desc[0] == 4 ) )
	{
		cdc->TelephoneModes = desc[3] & 7;
	}

	desc = CDC_FindFunctional( cdc, 0x05, 7 );

	if ( ! desc )
	{
		master = TelephoneMaster( cdc );

		if ( master != cdc->Info.InterfaceNumber )
		{
			desc = CDC_FindInterfaceFunctional( cdc, master, 0x05, 7 );
		}
	}

	if ( ( desc ) && ( desc[0] == 7 ) )
	{
		cdc->TelephoneStates = desc[3];
	}
}

// --

static S32
WirelessMobileTopology( const struct CDCInterface *cdc, const U8 *members )
{
	static const U8 empty[256];

	const U8 *desc;
	U8 audio[256];
	U32 offset;
	U32 length;
	U32 index;
	S32 selected;
	S32 header;

	IExec->CopyMem( empty, audio, sizeof( audio ) );

	selected = FALSE;
	header = FALSE;

	for ( offset = 0; offset + 2 <= cdc->ConfigSize; offset += length )
	{
		desc = cdc->Config + offset;
		length = desc[0];

		if ( ( length < 2 ) || ( length > cdc->ConfigSize - offset ) )
		{
			return ( FALSE );
		}

		if ( desc[1] == DSCTYPE_Interface )
		{
			if ( length < 9 )
			{
				return ( FALSE );
			}

			selected = ( desc[2] == cdc->Info.InterfaceNumber ) && ( ! desc[3] );

			if ( ( ! desc[3] ) && ( desc[5] == USBCLASS_Audio ) )
			{
				audio[desc[2]] = desc[6];
			}
		}
		else if ( ( selected ) && ( desc[1] == 0x24 ) )
		{
			header = ( length == 5 ) && ( ! desc[2] );
			selected = FALSE;
		}
	}

	if ( ! header )
	{
		return ( FALSE );
	}

	for ( index = 4; index < members[0]; index++ )
	{
		// The first member is AudioControl. The rest are distinct AudioStreaming interfaces.
		if ( audio[members[index]] != ( index == 4 ? 1 : 2 ) )
		{
			return ( FALSE );
		}

		audio[members[index]] = 0;
	}

	return ( TRUE );
}

// --

S32
CDC_TelephoneConfig( const struct CDCInterface *cdc )
{
	const U8 *desc;
	U16 endpoint;
	U8 protocol;

	protocol = cdc->Info.Protocol;
	endpoint = 0;

	if ( ! cdc->Config )
	{
		return ( FALSE );
	}

	desc = CDC_FindFunctional( cdc, 0x18, 3 );

	if ( ! desc )
	{
		return ( ( protocol <= 1 ) && ( CDC_NoticeEndpoint( cdc, &endpoint, FALSE, FALSE ) >= 0 ) );
	}

	if ( ( ! protocol ) || ( cdc->MaxCommand < 256 ) || ( ( protocol > 6 ) && ( protocol != 0xfe ) ) )
	{
		return ( FALSE );
	}

	if ( CDC_NoticeEndpoint( cdc, &endpoint, TRUE, FALSE ) < 0 )
	{
		return ( FALSE );
	}

	if ( ( protocol == 0xfe ) && ( ! CDC_FindFunctional( cdc, 0x16, 22 ) ) )
	{
		return ( FALSE );
	}

	desc = CDC_FindFunctional( cdc, 0x06, 7 );

	return ( ( desc ) && ( desc[3] == cdc->Info.InterfaceNumber ) && ( WirelessMobileTopology( cdc, desc ) ) );
}

// --

S32
CDC_TelephoneRequest( const struct CDCInterface *cdc, const struct CDCRequest *request )
{
	const struct USB2_CDCCommand *command;

	const U8 *desc;
	U32 index;

	command = &request->Command;

	if ( cdc->MaxCommand )
	{
		return ( ( command->Request == 1 ) || ( ( ! command->Request ) && ( request->Length <= cdc->MaxCommand ) ) );
	}

	switch ( command->Request )
	{
		case 0x02:
		case 0x03:
		case 0x04:
		{
			desc = CDC_FindFunctional( cdc, 0x07, 6 );

			if ( ( command->Value != CDC_COUNTRY_SETTING ) || ( ! desc ) || ( desc[0] & 1 ) )
			{
				return ( FALSE );
			}

			if ( command->Request != 0x02 )
			{
				return ( TRUE );
			}

			for ( index = 4; index + 1 < desc[0]; index += 2 )
			{
				if ( ( request->Data[0] == desc[index] ) && ( request->Data[1] == desc[index + 1] ) )
				{
					return ( TRUE );
				}
			}

			return ( FALSE );
		}
		case 0x30:
			return ( ( cdc->TelephoneRingers ) && ( request->Data[0] <= cdc->TelephoneRingers ) &&
				( ! request->Data[2] ) && ( ! ( request->Data[3] & 0x7f ) ) );
		case 0x32:
			return ( ( cdc->TelephoneModes & ( 1U << command->Value ) ) != 0 );
		case 0x33:
			return ( cdc->TelephoneModes != 0 );
		case 0x34:
			return ( request->Length == ( command->Value == 4 ? 1U : 0U ) );
		case 0x36:
		{
			const char *symbol;

			for ( index = 0; index < request->Length; index++ )
			{
				symbol = "0123456789*#PpTt!,;WwDdUu";

				while ( ( *symbol ) && ( *symbol != request->Data[index] ) )
				{
					symbol++;
				}

				if ( ! *symbol )
				{
					return ( FALSE );
				}
			}

			return ( TRUE );
		}
		case 0x31:
		case 0x35:
			return ( TRUE );
		default:
			return ( FALSE );
	}
}

// --
