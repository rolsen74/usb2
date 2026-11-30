
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Legacy.h"

// --

#define PALM_QUERY ( REQTYPE_Read | REQTYPE_Vendor | REQTYPE_EndPoint )
#define PALM_SIMPLE_INFO 0x03
#define PALM_EXTENDED_INFO 0x04
#define PALM_CLOSE 0x02

// --

static S32
MatchEndpoints( struct LegacyTarget *target, U8 input, U8 output )
{
	U32 index;
	S32 in_found;
	S32 out_found;

	if ( ( ! input ) || ( input > 15 ) || ( ! output ) || ( output > 15 ) )
	{
		return ( FALSE );
	}

	in_found = FALSE;
	out_found = FALSE;

	for ( index = 0; index < target->InputCount; index++ )
	{
		in_found |= target->Inputs[index] == ( input | EPADR_Dir_In );
	}

	for ( index = 0; index < target->OutputCount; index++ )
	{
		out_found |= target->Outputs[index] == output;
	}

	if ( ( ! in_found ) || ( ! out_found ) )
	{
		return ( FALSE );
	}

	target->Inputs[0] = input | EPADR_Dir_In;
	target->Outputs[0] = output;
	target->InputCount = 1;
	target->OutputCount = 1;

	return ( TRUE );
}

// --

S32
Legacy_PalmOpen( struct USB2_Register *reg, struct LegacyTarget *target, S32 select_endpoints )
{
	U8 reply[20];
	U8 *entry;
	U8 input;
	U8 output;
	U32 index;
	S32 size;

	size = Legacy_Control( reg, PALM_QUERY, PALM_EXTENDED_INFO, 0, 0, reply, sizeof( reply ) );

	if ( ( size >= 4 ) && ( reply[0] <= 2 ) && ( size >= 4 + reply[0] * 8 ) )
	{
		for ( index = 0; index < reply[0]; index++ )
		{
			entry = reply + 4 + index * 8;
			input = reply[1] ? entry[5] >> 4 : entry[4];
			output = reply[1] ? entry[5] & 15 : entry[4];

			if ( ( select_endpoints ) &&
				( ( ! memcmp( entry, "sync", 4 ) ) || ( ! memcmp( entry, "cnys", 4 ) ) ) )
			{
				return ( MatchEndpoints( target, input, output ) );
			}
		}

		return ( TRUE );
	}

	size = Legacy_Control( reg, PALM_QUERY, PALM_SIMPLE_INFO, 0, 0, reply, 6 );

	if ( ( size < 2 ) || ( reply[1] ) || ( reply[0] > 2 ) || ( size < 2 + reply[0] * 2 ) )
	{
		return ( FALSE );
	}

	for ( index = 0; index < reply[0]; index++ )
	{
		entry = reply + 2 + index * 2;

		if ( ( select_endpoints ) && ( entry[0] == 2 ) )
		{
			return ( MatchEndpoints( target, entry[1], entry[1] ) );
		}
	}

	return ( TRUE );
}

// --

void
Legacy_PalmClose( struct USB2_Register *reg )
{
	U8 reply[18];

	Legacy_Control( reg, PALM_QUERY, PALM_CLOSE, 0, 0, reply, sizeof( reply ) );
}

// --
