
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include <devices/usb2env.h>
#include <stdio.h>
#include <stdlib.h>
#include "SDRWindow.h"
#include "../../../Drivers/SDR/src/FM.h"

// --

#define PRESETS_VAR USB2_ENV( "USB2SDR-Stations" )
#define PRESET_STORE_SIZE ( PRESET_LIMIT * 10 + 1 )

// --

static BOOL
HasPreset( const struct SDRWindow *app, U32 frequency )
{
	U32 index;

	for( index = 0; index < app->PresetCount; index++ )
	{
		if ( app->Presets[index] == frequency )
		{
			return ( TRUE );
		}
	}

	return ( FALSE );
}

// --

static void
AddPreset( struct SDRWindow *app, U32 frequency )
{
	U32 index;

	index = app->PresetCount++;
	app->Presets[index] = frequency;
	app->PresetLabels[index + 1] = app->PresetText[index];
	app->PresetLabels[index + 2] = NULL;

	snprintf( app->PresetText[index], sizeof( app->PresetText[index] ), "%lu.%03lu MHz",
		(unsigned long) frequency / 1000000, (unsigned long) frequency % 1000000 / 1000 );
}

// --

void
SDR_LoadPresets( struct SDRWindow *app )
{
	char text[PRESET_STORE_SIZE];
	char *cursor;
	char *end;
	unsigned long frequency;
	S32 length;

	app->PresetCount = 0;
	app->PresetLabels[0] = "Choose a preset";
	app->PresetLabels[1] = NULL;

	length = USB2_GetEnv( IDOS, PRESETS_VAR, text, sizeof( text ), GVF_GLOBAL_ONLY );

	if ( ( length <= 0 ) || ( (U32) length >= sizeof( text ) ) )
	{
		return;
	}

	text[length] = '\0';
	cursor = text;

	while( ( *cursor ) && ( app->PresetCount < PRESET_LIMIT ) )
	{
		frequency = strtoul( cursor, &end, 10 );

		if ( ( end == cursor ) || ( ( *end ) && ( *end != ' ' ) ) )
		{
			break;
		}

		if ( ( frequency >= SDR_FM_MIN_HZ ) && ( frequency <= SDR_FM_MAX_HZ ) && ( ! HasPreset( app, frequency ) ) )
		{
			AddPreset( app, frequency );
		}

		cursor = end;
	}
}

// --

const char *
SDR_SavePreset( struct SDRWindow *app, U32 frequency )
{
	char text[PRESET_STORE_SIZE];
	U32 index;
	U32 length;

	if ( ( frequency < SDR_FM_MIN_HZ ) || ( frequency > SDR_FM_MAX_HZ ) )
	{
		return ( "Select an FM frequency from 87.5 to 108 MHz first." );
	}

	if ( HasPreset( app, frequency ) )
	{
		return ( "That station is already saved." );
	}

	if ( app->PresetCount == PRESET_LIMIT )
	{
		return ( "The station preset list is full." );
	}

	length = 0;

	for( index = 0; index < app->PresetCount; index++ )
	{
		length += snprintf( text + length, sizeof( text ) - length, "%lu ", (unsigned long) app->Presets[index] );
	}

	length += snprintf( text + length, sizeof( text ) - length, "%lu", (unsigned long) frequency );

	if ( ! USB2_SetEnv( IDOS, PRESETS_VAR, text, length, GVF_GLOBAL_ONLY | GVF_SAVE_VAR ) )
	{
		return ( "Could not save the station presets." );
	}

	AddPreset( app, frequency );

	return ( NULL );
}

// --
