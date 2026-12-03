
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"

// --

#define AUDIO_CLOCK_SOURCE 0x0a

// --

SEC_CODE const U8 *
Audio_ControlInterface( const struct AudioUnit *unit, U32 config_size, U32 *stream_count )
{
	const U8 *data;
	const U8 *limit;
	const U8 *control;
	const U8 *associated;

	U32 control_count;
	U32 first_interface;
	U32 end_interface;
	U32 streams;

	data = (PTR) unit->StartMsg->ConfigDescriptors;
	limit = data + config_size;
	control = NULL;
	associated = NULL;
	control_count = 0;
	first_interface = 256;
	end_interface = 256;
	streams = 0;

	while( limit - data >= 2 )
	{
		if ( ( data[0] < 2 ) || ( data[0] > limit - data ) )
		{
			return ( NULL );
		}

		if ( ( data[1] == DSCTYPE_Interface_Association ) && ( data[0] >= 8 ) &&
			( unit->InterfaceNr >= data[2] ) && ( unit->InterfaceNr < data[2] + data[3] ) )
		{
			first_interface = data[2];
			end_interface = first_interface + data[3];
			streams = 0;
		}
		else if ( ( data[1] == DSCTYPE_Interface ) && ( data[0] >= 9 ) &&
			( ! data[3] ) && ( data[5] == USBCLASS_Audio ) && ( data[6] == 1 ) &&
			( data[7] == unit->Protocol ) )
		{
			control = data;
			control_count++;

			if ( data[2] == first_interface )
			{
				associated = data;
			}
		}
		else if ( ( data[1] == DSCTYPE_Interface ) && ( data[0] >= 9 ) &&
			( ! data[3] ) && ( data[5] == USBCLASS_Audio ) && ( data[6] == 2 ) &&
			( data[7] == unit->Protocol ) &&
			( ( first_interface == 256 ) || ( ( data[2] >= first_interface ) && ( data[2] < end_interface ) ) ) )
		{
			streams++;
		}

		data += data[0];
	}

	if ( first_interface < 256 )
	{
		control = associated;
	}
	else if ( control_count != 1 )
	{
		control = NULL;
	}

	if ( data != limit )
	{
		return ( NULL );
	}

	*stream_count = streams;

	return ( control );
}

// --

SEC_CODE S32
Audio_FindClock( struct AudioUnit *unit, U32 config_size, U16 terminal, U8 endpoint, struct AudioClockPath *clock_path )
{
	const U8 *data;
	const U8 *limit;
	const U8 *control;
	const U8 *entity;

	U32 streams;
	U32 hops;
	U32 count;
	U32 index;
	U32 source_type;
	U32 selector_size;
	U8 path[AUDIO_CLOCK_PATH_LIMIT];
	U8 multipliers[AUDIO_CLOCK_PATH_LIMIT];
	U8 clock;
	U8 terminal_type;
	U8 pins;
	U8 selected;
	S32 uac3;

	if ( unit->Protocol == AUDIO_PROTOCOL_UAC4 )
	{
		return ( Audio_UAC4Clock( unit, config_size, terminal, clock_path ) );
	}

	control = Audio_ControlInterface( unit, config_size, &streams );

	if ( ( ! control ) || ( ! terminal ) )
	{
		return ( FALSE );
	}

	limit = (const U8 *) unit->StartMsg->ConfigDescriptors + config_size;
	uac3 = unit->Protocol == AUDIO_PROTOCOL_UAC3;
	source_type = AUDIO_CLOCK_SOURCE + uac3;
	selector_size = uac3 ? 11 : 7;
	count = 0;
	clock_path->Entity = 0;
	clock_path->Writable = FALSE;
	clock_path->Validity = FALSE;
	clock_path->RangeValues = FALSE;
	clock_path->HasSelector = FALSE;
	clock_path->Selector = 0;
	clock_path->SelectorPins = 0;
	clock_path->SelectorPin = 0;
	clock_path->SelectorCount = 0;
	clock_path->MultiplierCount = 0;
	clock_path->SelectorWritable = FALSE;

	if ( ( uac3 ) && ( ! Audio_UAC3Wake( unit, control, limit, terminal ) ) )
	{
		return ( FALSE );
	}

	// The stream links to a USB input terminal for playback, or output for capture.
	terminal_type = ( endpoint & EPADR_Dir_Mask ) ? 3 : 2;
	clock = 0;
	entity = NULL;

	for( data = control + control[0]; ( data < limit ) && ( data[1] != DSCTYPE_Interface ); data += data[0] )
	{
		if ( ( data[0] >= ( uac3 ? ( terminal_type == 3 ? 19 : 20 ) : 12 ) ) && ( data[1] == 0x24 ) && ( data[2] == terminal_type ) &&
			( data[3] == terminal ) && ( data[4] == 1 ) && ( data[5] == 1 ) )
		{
			clock = data[terminal_type == 3 ? 8 : 7];
			break;
		}
	}

	if ( ! clock )
	{
		return ( FALSE );
	}

	for( hops = 0; hops < AUDIO_CLOCK_PATH_LIMIT; hops++ )
	{
		if ( ! clock )
		{
			return ( FALSE );
		}

		for( index = 0; index < hops; index++ )
		{
			if ( path[index] == clock )
			{
				return ( FALSE );
			}
		}

		path[hops] = clock;
		entity = NULL;

		for( data = control + control[0]; ( data < limit ) && ( data[1] != DSCTYPE_Interface ); data += data[0] )
		{
			if ( ( data[0] >= 4 ) && ( data[1] == 0x24 ) &&
				( data[2] >= source_type ) && ( data[2] <= source_type + 2 ) && ( data[3] == clock ) )
			{
				if ( entity )
				{
					return ( FALSE );
				}

				entity = data;
			}
		}

		if ( ! entity )
		{
			return ( FALSE );
		}

		if ( entity[2] == source_type )
		{
			if ( ( entity[0] < ( uac3 ? 12 : 8 ) ) || ( ! ( entity[5] & 1 ) ) )
			{
				return ( FALSE );
			}

			if ( ! Audio_ClockRatio( unit, control[2], multipliers, count, clock_path ) )
			{
				return ( FALSE );
			}

			clock_path->Interface = control[2];
			clock_path->Entity = clock;
			clock_path->MultiplierCount = count;
			clock_path->Writable = ( entity[5] & 3 ) == 3;
			clock_path->Validity = ( entity[5] & 0x0c ) == 0x04;

			return ( TRUE );
		}

		if ( entity[2] == source_type + 2 )
		{
			// Both ratio controls are read-only and both values are required.
			if ( ( entity[0] != ( uac3 ? 11 : 7 ) ) || ( entity[5] != 0x05 ) )
			{
				return ( FALSE );
			}

			multipliers[count++] = clock;
			clock = entity[4];

			continue;
		}

		if ( entity[0] < selector_size )
		{
			return ( FALSE );
		}

		pins = entity[4];

		if ( ( ! pins ) || ( entity[0] < selector_size + pins ) || ( ! ( entity[5 + pins] & 1 ) ) )
		{
			return ( FALSE );
		}

		if ( ( Audio_EntityControl( unit, control[2], clock, 0x0100, 1, TRUE, & selected, 1 ) != 1 ) ||
			( ! selected ) || ( selected > pins ) )
		{
			return ( FALSE );
		}

		clock_path->Selectors[clock_path->SelectorCount] = clock;
		clock_path->SelectedPins[clock_path->SelectorCount++] = selected;

		if ( ! clock_path->HasSelector )
		{
			clock_path->HasSelector = TRUE;
			clock_path->Selector = clock;
			clock_path->SelectorPins = pins;
			clock_path->SelectorPin = selected;
			clock_path->SelectorWritable = ( entity[5 + pins] & 3 ) == 3;
		}

		clock = entity[4 + selected];
	}

	return ( FALSE );
}

// --
