
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "All.h"

// --

#define NCM_WAKE_SELECTOR 0x0200

static U32
WakeSize( const struct USB2NCMWakeControl *wake )
{
	switch ( wake->WakeType )
	{
		case USB2_NCM_WAKE_REASON:
			return ( 65535 );
		case USB2_NCM_WAKE_PATTERN:
			return ( 6 + wake->MaximumPatternBytes + ( wake->MaximumPatternBytes + 7 ) / 8 );
		case USB2_NCM_WAKE_ANY_PACKET:
			return ( 4 );
		case USB2_NCM_WAKE_TCP_UDP_PORT:
			return ( 4 + 2 * ( wake->MaximumTCPPorts + wake->MaximumUDPPorts ) );
		default:
			return ( 2 );
	}
}

// --

static S32
ValidWake( const struct USB2NCMWakeControl *wake, const U8 *data, U32 size )
{
	U32 pattern;
	U32 remainder;

	if ( size < 2 )
	{
		return ( FALSE );
	}

	if ( wake->WakeType == USB2_NCM_WAKE_REASON )
	{
		if ( ( size < 4 ) || ( size != 4U + CDC_Get16( data + 2 ) ) ||
			( data[1] > USB2_NCM_WAKE_MDNS_RESPONDER ) ||
			( ( data[1] != USB2_NCM_WAKE_PATTERN ) && ( data[0] ) ) )
		{
			return ( FALSE );
		}

		return ( ( CDC_Get16( data ) ) || ( size == 4 ) );
	}

	if ( CDC_Get16( data ) & ~1U )
	{
		return ( FALSE );
	}

	switch ( wake->WakeType )
	{
		case USB2_NCM_WAKE_PATTERN:
			if ( ( size < 6 ) || ( CDC_Get16( data + 2 ) != wake->Filter ) )
			{
				return ( FALSE );
			}

			pattern = CDC_Get16( data + 4 );
			remainder = pattern & 7;

			if ( ( pattern > wake->MaximumPatternBytes ) || ( ( data[0] & 1 ) && ( ! pattern ) ) ||
				( size != 6 + pattern + ( pattern + 7 ) / 8 ) )
			{
				return ( FALSE );
			}

			return ( ( ! remainder ) || ( ! ( data[size - 1] >> remainder ) ) );

		case USB2_NCM_WAKE_ANY_PACKET:
			return ( ( size == 4 ) && ( ! ( CDC_Get16( data + 2 ) & ~wake->PacketTypes ) ) );

		case USB2_NCM_WAKE_TCP_UDP_PORT:
			return ( ( size >= 4 ) && ( data[2] <= wake->MaximumTCPPorts ) &&
				( data[3] <= wake->MaximumUDPPorts ) && ( size == 4U + 2U * ( data[2] + data[3] ) ) );

		default:
			return ( size == 2 );
	}
}

// --

S32
NCM_WakeControl( struct devUnit *unit, struct IOSana2Req *request )
{
	struct USB2NCMWakeControl wake;

	U8 *data;
	U16 value;
	U16 index;
	U32 size;
	U32 actual;
	S32 error;

	if ( ! unit->unit_NCMExtended )
	{
		return ( S2ERR_NOT_SUPPORTED );
	}

	if ( ( ! request->ios2_Data ) || ( request->ios2_DataLength != sizeof( wake ) ) )
	{
		return ( S2ERR_BAD_ARGUMENT );
	}

	memcpy( &wake, request->ios2_Data, sizeof( wake ) );

	if ( ( wake.Version != USB2_NCM_WAKE_CONTROL_VERSION ) || ( wake.Operation > USB2_NCM_WAKE_SET ) )
	{
		return ( S2ERR_BAD_ARGUMENT );
	}

	wake.Actual = 0;
	wake.Supported = unit->unit_NCMWake;
	wake.MaximumPatterns = unit->unit_NCMWakeCaps.Patterns;
	wake.MaximumPatternBytes = unit->unit_NCMWakeCaps.PatternBytes;
	wake.PacketTypes = unit->unit_NCMWakeCaps.PacketTypes;
	wake.MaximumTCPPorts = unit->unit_NCMWakeCaps.TCPPorts;
	wake.MaximumUDPPorts = unit->unit_NCMWakeCaps.UDPPorts;

	if ( wake.Operation == USB2_NCM_WAKE_GET_SUPPORTED )
	{
		memcpy( request->ios2_Data, &wake, sizeof( wake ) );

		return ( S2ERR_NO_ERROR );
	}

	if ( ( ( wake.WakeType > USB2_NCM_WAKE_MDNS_RESPONDER ) && ( wake.WakeType != USB2_NCM_WAKE_REASON ) ) ||
		( ( wake.WakeType == USB2_NCM_WAKE_REASON ) && ( wake.Operation != USB2_NCM_WAKE_GET ) ) ||
		( ( wake.WakeType != USB2_NCM_WAKE_PATTERN ) && ( wake.Filter ) ) ||
		( ( wake.Length ) && ( ! wake.Buffer ) ) )
	{
		return ( S2ERR_BAD_ARGUMENT );
	}

	if ( ( wake.WakeType != USB2_NCM_WAKE_REASON ) && ( ! ( wake.Supported & ( 1U << wake.WakeType ) ) ) )
	{
		return ( S2ERR_NOT_SUPPORTED );
	}

	if ( ( wake.WakeType == USB2_NCM_WAKE_REASON ) && ( ! wake.Supported ) )
	{
		return ( S2ERR_NOT_SUPPORTED );
	}

	if ( ( wake.WakeType == USB2_NCM_WAKE_PATTERN ) && ( wake.Filter >= wake.MaximumPatterns ) )
	{
		return ( S2ERR_BAD_ARGUMENT );
	}

	size = WakeSize( &wake );
	index = NCM_WAKE_SELECTOR | unit->unit_USBInterface->IFC_Num;
	value = wake.WakeType << 8;

	if ( wake.Operation == USB2_NCM_WAKE_SET )
	{
		if ( ( ! wake.Length ) || ( wake.Length > size ) )
		{
			return ( S2ERR_BAD_ARGUMENT );
		}

		size = wake.Length;
	}
	else
	{
		value |= wake.Filter;
	}

	data = IExec->AllocVecTags( size, TAG_END );

	if ( ! data )
	{
		return ( S2ERR_NO_RESOURCES );
	}

	if ( wake.Operation == USB2_NCM_WAKE_SET )
	{
		memcpy( data, wake.Buffer, size );

		if ( ! ValidWake( &wake, data, size ) )
		{
			error = S2ERR_BAD_ARGUMENT;
		}
		else
		{
			error = Wired_ControlRequest( unit, 0x21, NCM_SET_EXTENDED_FEATURE, value, index, data, size );

			if ( ! error )
			{
				wake.Actual = size;
			}
		}
	}
	else
	{
		error = Wired_ControlRead( unit, NCM_GET_EXTENDED_FEATURE, value, index, data, size, &actual );

		if ( ! error )
		{
			if ( ! ValidWake( &wake, data, actual ) )
			{
				error = S2ERR_SOFTWARE;
			}
			else
			{
				wake.Actual = actual;

				if ( actual > wake.Length )
				{
					error = S2ERR_MTU_EXCEEDED;
				}
				else
				{
					memcpy( wake.Buffer, data, actual );
				}
			}
		}
	}

	IExec->FreeVec( data );

	memcpy( request->ios2_Data, &wake, sizeof( wake ) );

	if ( error == USB2Err_Device_Detached )
	{
		request->ios2_WireError = S2WERR_UNIT_DISCONNECTED;

		return ( S2ERR_OUTOFSERVICE );
	}

	return ( error < 0 ? S2ERR_SOFTWARE : error );
}

// --
