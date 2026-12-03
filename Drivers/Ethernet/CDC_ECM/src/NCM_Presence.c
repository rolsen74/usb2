
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "All.h"

// --

#define NCM_PRESENCE_SELECTOR 0x0300U
#define NCM_PRESENCE_ARP_HEADER 10U
#define NCM_PRESENCE_MDNS_HEADER 8U

// --

S32
NCM_ReadPresenceCaps( struct NCMPresenceCaps *caps, const U8 *descriptor, U32 size )
{
	struct NCMPresenceCaps *type;

	U8 selector;
	U16 entry_size;

	if ( size < 5 )
	{
		return ( FALSE );
	}

	selector = descriptor[4];

	if ( selector >= NCM_PRESENCE_TYPES )
	{
		return ( TRUE );
	}

	type = &caps[selector];

	if ( type->Identifiers )
	{
		return ( FALSE );
	}

	if ( selector == USB2_NCM_PRESENCE_MDNS )
	{
		if ( size != 9 )
		{
			return ( FALSE );
		}

		type->Entries = CDC_Get16( descriptor + 5 );
		type->Payload = MIN( CDC_Get16( descriptor + 7 ), 65535U - NCM_PRESENCE_MDNS_HEADER );
		type->Identifiers = ( ( type->Entries ) && ( type->Payload ) );
	}
	else
	{
		if ( ( size != 8 ) || ( descriptor[6] > descriptor[5] ) )
		{
			return ( FALSE );
		}

		entry_size = ( selector == USB2_NCM_PRESENCE_ARP ) ? 8 : 32;
		type->Entries = descriptor[5];
		type->Local = descriptor[6];
		type->Identifiers = descriptor[7];
		type->Payload = type->Entries * entry_size;
	}

	return ( TRUE );
}

// --

static S32
RecordName( const U8 *data, U32 size, U32 *cursor )
{
	U32 pos;
	U32 next;
	U32 expanded;
	U32 label;
	U32 jumps;

	pos = *cursor;
	next = 0;
	expanded = 0;
	jumps = 0;

	while( pos < size )
	{
		label = data[pos++];

		if ( ! label )
		{
			*cursor = next ? next : pos;

			return ( TRUE );
		}

		if ( ( label & 0xc0 ) == 0xc0 )
		{
			if ( ( pos == size ) || ( jumps++ >= 255 ) )
			{
				return ( FALSE );
			}

			if ( ! next )
			{
				next = pos + 1;
			}

			label = ( ( label & 0x3f ) << 8 ) | data[pos];

			if ( label >= pos - 1 )
			{
				return ( FALSE );
			}

			pos = label;
		}
		else
		{
			if ( ( label > 63 ) || ( label > size - pos ) || ( expanded + label + 1 >= 255 ) )
			{
				return ( FALSE );
			}

			expanded += label + 1;
			pos += label;
		}
	}

	return ( FALSE );
}

// --

static S32
ValidRecords( const U8 *data, U32 length, const struct NCMPresenceCaps *caps )
{
	U32 payload;
	U32 cursor;
	U32 count;
	U32 bytes;

	if ( length < NCM_PRESENCE_MDNS_HEADER )
	{
		return ( FALSE );
	}

	payload = CDC_Get16( data + 2 );
	cursor = CDC_Get16( data + 4 );
	count = CDC_Get16( data + 6 );

	if ( ( length - NCM_PRESENCE_MDNS_HEADER != payload ) || ( payload > caps->Payload ) ||
		( cursor > payload ) || ( count > caps->Entries ) || ( ( data[0] & 1 ) && ( ! count ) ) )
	{
		return ( FALSE );
	}

	data += NCM_PRESENCE_MDNS_HEADER;

	while( count-- )
	{
		if ( ( ! RecordName( data, payload, &cursor ) ) || ( payload - cursor < 10 ) )
		{
			return ( FALSE );
		}

		bytes = ( (U32) data[cursor + 8] << 8 ) | data[cursor + 9];
		cursor += 10;

		if ( bytes > payload - cursor )
		{
			return ( FALSE );
		}

		cursor += bytes;
	}

	return ( cursor == payload );
}

// --

static S32
ValidPresence( U32 type, const U8 *data, U32 length, const struct NCMPresenceCaps *caps )
{
	U32 entry_size;

	if ( ( length < 2 ) || ( CDC_Get16( data ) & ~1U ) )
	{
		return ( FALSE );
	}

	if ( type == USB2_NCM_PRESENCE_MDNS )
	{
		return ( ValidRecords( data, length, caps ) );
	}

	if ( ( length < NCM_PRESENCE_ARP_HEADER ) || ( data[2] > caps->Entries ) ||
		( data[3] > data[2] ) || ( data[3] > caps->Local ) || ( data[4] & 1 ) )
	{
		return ( FALSE );
	}

	entry_size = ( type == USB2_NCM_PRESENCE_ARP ) ? 8 : 32;

	return ( length == NCM_PRESENCE_ARP_HEADER + data[2] * entry_size );
}

// --

S32
NCM_PresenceCommand( struct devUnit *unit, struct IOSana2Req *request )
{
	struct USB2NCMPresence transfer;
	const struct NCMPresenceCaps *caps;

	U8 clear[NCM_PRESENCE_ARP_HEADER];
	U8 *data;
	U16 index;
	U16 value;
	U32 length;
	U32 actual;
	U32 header;
	S32 error;

	if ( ! unit->unit_NCMExtended )
	{
		return ( S2ERR_NOT_SUPPORTED );
	}

	if ( ( ! request->ios2_Data ) || ( request->ios2_DataLength != sizeof( transfer ) ) )
	{
		return ( S2ERR_BAD_ARGUMENT );
	}

	memcpy( &transfer, request->ios2_Data, sizeof( transfer ) );

	if ( ( transfer.Version != USB2_NCM_PRESENCE_VERSION ) || ( transfer.Type >= NCM_PRESENCE_TYPES ) ||
		( transfer.Operation > USB2_NCM_PRESENCE_CLEAR ) )
	{
		return ( S2ERR_BAD_ARGUMENT );
	}

	caps = &unit->unit_NCMPresence[transfer.Type];
	header = ( transfer.Type == USB2_NCM_PRESENCE_MDNS ) ? NCM_PRESENCE_MDNS_HEADER : NCM_PRESENCE_ARP_HEADER;

	transfer.MaximumEntries = caps->Entries;
	transfer.MaximumLocalEntries = caps->Local;
	transfer.MaximumIdentifiers = caps->Identifiers;
	transfer.MaximumPayload = caps->Identifiers ? header + caps->Payload : 0;
	transfer.Actual = 0;

	if ( transfer.Operation == USB2_NCM_PRESENCE_CAPABILITIES )
	{
		memcpy( request->ios2_Data, &transfer, sizeof( transfer ) );

		return ( S2ERR_NO_ERROR );
	}

	if ( ! caps->Identifiers )
	{
		return ( S2ERR_NOT_SUPPORTED );
	}

	if ( transfer.Identifier >= caps->Identifiers )
	{
		return ( S2ERR_BAD_ARGUMENT );
	}

	index = unit->unit_USBInterface->IFC_Num | NCM_PRESENCE_SELECTOR;
	value = ( transfer.Type << 8 ) | transfer.Identifier;
	data = clear;
	length = header;
	actual = 0;

	if ( transfer.Operation == USB2_NCM_PRESENCE_CLEAR )
	{
		memset( clear, 0, sizeof( clear ) );
	}
	else
	{
		if ( ( ! transfer.Buffer ) || ( transfer.Length < header ) )
		{
			return ( S2ERR_BAD_ARGUMENT );
		}

		length = transfer.MaximumPayload;

		if ( transfer.Operation == USB2_NCM_PRESENCE_SET )
		{
			if ( transfer.Length > length )
			{
				return ( S2ERR_BAD_ARGUMENT );
			}

			length = transfer.Length;
		}

		data = IExec->AllocVecTags( length, TAG_END );

		if ( ! data )
		{
			return ( S2ERR_NO_RESOURCES );
		}
	}

	if ( transfer.Operation == USB2_NCM_PRESENCE_GET )
	{
		error = Wired_ControlRead( unit, NCM_GET_EXTENDED_FEATURE, value, index, data, length, &actual );

		if ( ! error )
		{
			if ( ! ValidPresence( transfer.Type, data, actual, caps ) )
			{
				error = S2ERR_SOFTWARE;
			}
			else
			{
				transfer.Actual = actual;

				if ( actual > transfer.Length )
				{
					error = S2ERR_MTU_EXCEEDED;
				}
				else
				{
					memcpy( transfer.Buffer, data, actual );
				}
			}
		}
	}
	else
	{
		if ( transfer.Operation == USB2_NCM_PRESENCE_SET )
		{
			memcpy( data, transfer.Buffer, length );
		}

		if ( ! ValidPresence( transfer.Type, data, length, caps ) )
		{
			error = S2ERR_BAD_ARGUMENT;
		}
		else
		{
			error = Wired_ControlRequest( unit, 0x21, NCM_SET_EXTENDED_FEATURE, value, index, data, length );

			if ( ! error )
			{
				transfer.Actual = length;
			}
		}
	}

	if ( data != clear )
	{
		IExec->FreeVec( data );
	}

	memcpy( request->ios2_Data, &transfer, sizeof( transfer ) );

	if ( error == USB2Err_Device_Detached )
	{
		request->ios2_WireError = S2WERR_UNIT_DISCONNECTED;

		return ( S2ERR_OUTOFSERVICE );
	}

	return ( error < 0 ? S2ERR_SOFTWARE : error );
}

// --
