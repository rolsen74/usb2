/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef DEVICES_USB2DEFAULTS_H
#define DEVICES_USB2DEFAULTS_H

#include <devices/usb2.h>
#include <devices/usb2audio.h>
#include <devices/usb2env.h>
#include <interfaces/exec.h>
#include <interfaces/usb2units.h>

#define USB2_PREFS_VAR "USB2-Prefs"
#define USB2_AHI_PLAYBACK_VOLUME_VAR "USB2-AHI-PlaybackVolume"
#define USB2_AUDIO_UNITS_VAR "USB2-AudioUnits"
#define USB2_NUMLOCK_VAR "USB2-NumLock"
#define USB2_CAPSLOCK_VAR "USB2-CapsLock"
#define USB2_NOTIFICATIONS_VAR "USB2-Notifications"
#define USB2_NOTIFICATION_PREFS_VAR "USB2-NotificationPrefs"
#define USB2_DEFAULTS_VAR "USB2-DefaultUnits"
#define USB2_DEFAULT_UNIT 65536UL
#define USB2_UNIT_AUTOMATIC (-1)
#define USB2_UNIT_FIRST (-2)
#define USB2_MAX_DEFAULT_UNIT 65535
#define USB2_PREF_AUTO "automatic"
#define USB2_PREF_FIRST "first"
#define USB2_PREF_SELECTOR_SIZE 96
#define USB2_PREFS_TEXT_SIZE ( 2 * USB2_PREF_SELECTOR_SIZE + 40 )

enum USB2DefaultDevice
{
	USB2_DEFAULT_SERIAL,
	USB2_DEFAULT_PARALLEL,
	USB2_DEFAULT_VIDEO,
	USB2_DEFAULT_PRINTER,
	USB2_DEFAULT_BLUETOOTH,
	USB2_DEFAULT_COUNT
};

struct USB2Prefs
{
	S32 Units[USB2_DEFAULT_COUNT];
	char Audio[USB2_PREF_SELECTOR_SIZE];
	char Ethernet[USB2_PREF_SELECTOR_SIZE];
};

struct USB2AudioUnitChoice
{
	char ID[AUDIO_ENDPOINT_ID_SIZE];
	char Name[AUDIO_ENDPOINT_NAME_SIZE];
};

#pragma push_macro("CopyMem")
#undef CopyMem

static inline BOOL
USB2_ReadAudioUnitChoices( struct DOSIFace *dos, struct ExecIFace *exec,
	struct USB2AudioUnitChoice *choices, BOOL legacy )
{
	struct
	{
		struct USB2AudioUnitChoice Units[USB2_AHI_UNIT_COUNT];
		char Extra;
	} data;

	LONG length;
	U32 unit;
	U32 count;

	if ( legacy )
	{
		length = USB2_GetBootEnv( dos, USB2_BOOT_ENV( "USB2-AudioPresets" ), (PTR) &data, sizeof( data ),
			GVF_GLOBAL_ONLY | GVF_BINARY_VAR | GVF_DONT_NULL_TERM );
	}
	else
	{
		length = USB2_GetBootEnv( dos, USB2_BOOT_ENV( USB2_AUDIO_UNITS_VAR ), (PTR) &data, sizeof( data ),
			GVF_GLOBAL_ONLY | GVF_BINARY_VAR | GVF_DONT_NULL_TERM );
	}

	count = legacy ? USB2_AHI_UNIT_COUNT - 1 : USB2_AHI_UNIT_COUNT;

	if ( length != (LONG) ( count * sizeof( data.Units[0] ) ) )
	{
		return ( FALSE );
	}

	for( unit = 0; unit < count; unit++ )
	{
		if ( ( data.Units[unit].ID[AUDIO_ENDPOINT_ID_SIZE - 1] ) ||
			( data.Units[unit].Name[AUDIO_ENDPOINT_NAME_SIZE - 1] ) )
		{
			return ( FALSE );
		}
	}

	if ( legacy )
	{
		// Preset 1 previously held a playback output. Preserve presets 2–4.
		choices[0].ID[0] = 0;
		choices[0].Name[0] = 0;
		choices[1].ID[0] = 0;
		choices[1].Name[0] = 0;

		exec->CopyMem( &data.Units[1], &choices[2], ( USB2_AHI_UNIT_COUNT - 2 ) * sizeof( choices[0] ) );
	}
	else
	{
		exec->CopyMem( &data.Units, choices, sizeof( data.Units ) );
	}

	return ( TRUE );
}

static inline U32
USB2_ReadLockMode( struct DOSIFace *dos, const char *name, const char *archive, const char *legacyArchive,
	U32 modes, U32 defaultMode )
{
	char text[4];
	S32 count;

	count = USB2_GetBootEnv( dos, name, archive, legacyArchive, text, sizeof( text ), GVF_GLOBAL_ONLY );

	if ( ( count == 1 ) && ( text[0] >= '0' ) && ( (U32) ( text[0] - '0' ) < modes ) )
	{
		return ( text[0] - '0' );
	}

	return ( defaultMode );
}

struct USB2AHILevelPath
{
	const char *Env;
	const char *Archive;
	const char *BootArchive;
};

static inline const struct USB2AHILevelPath *
USB2_AHILevelPath( U32 unit )
{
#define USB2_LEVEL_PATHS(name) { USB2_ENV( name ), "ENVARC:" USB2_ENV( name ), USB2_ENV_ARCHIVE USB2_ENV( name ) }
	static const struct USB2AHILevelPath paths[USB2_AHI_UNIT_COUNT] = {
		USB2_LEVEL_PATHS( USB2_AHI_PLAYBACK_VOLUME_VAR ),
		USB2_LEVEL_PATHS( "USB2-AudioLevel1" ),
		USB2_LEVEL_PATHS( "USB2-AudioLevel2" ),
		USB2_LEVEL_PATHS( "USB2-AudioLevel3" ),
		USB2_LEVEL_PATHS( "USB2-AudioLevel4" )
	};
#undef USB2_LEVEL_PATHS

	return ( &paths[unit] );
}

static inline U32
USB2_ReadAHIUnitLevel( struct DOSIFace *dos, U32 unit )
{
	const struct USB2AHILevelPath *path;

	U8 data[2];
	S32 count;

	path = USB2_AHILevelPath( unit );

	count = USB2_GetEnv( dos, path->Env, (PTR) data, sizeof( data ),
		GVF_GLOBAL_ONLY | GVF_BINARY_VAR | GVF_DONT_NULL_TERM );

	if ( ( count == 1 ) && ( data[0] <= USB2_AHI_PLAYBACK_VOLUME_FULL ) )
	{
		return ( data[0] );
	}

	count = USB2_ReadEnvArchive( dos, path->Archive, (PTR) data, sizeof( data ) );

	if ( count < 0 )
	{
		count = USB2_ReadEnvArchive( dos, path->BootArchive, (PTR) data, sizeof( data ) );
	}

	if ( ( count == 1 ) && ( data[0] <= USB2_AHI_PLAYBACK_VOLUME_FULL ) )
	{
		return ( data[0] );
	}

	return ( USB2_AHI_PLAYBACK_VOLUME_FULL );
}

static inline U32
USB2_ReadNumLock( struct DOSIFace *dos )
{
	return ( USB2_ReadLockMode( dos, USB2_BOOT_ENV( USB2_NUMLOCK_VAR ), USB2_NUMLOCK_COUNT, 0 ) );
}

static inline U32
USB2_ReadCapsLock( struct DOSIFace *dos )
{
	return ( USB2_ReadLockMode( dos, USB2_BOOT_ENV( USB2_CAPSLOCK_VAR ), USB2_CAPSLOCK_COUNT, 0 ) );
}

static inline U32
USB2_ReadNotifications( struct DOSIFace *dos )
{
	return ( USB2_ReadLockMode( dos, USB2_BOOT_ENV( USB2_NOTIFICATIONS_VAR ), USB2_NOTIFY_MASK + 1, USB2_NOTIFY_DESKTOP ) );
}

static inline S32
USB2_ValidNotificationPrefs( const struct USB2_NotificationPrefs *prefs )
{
	U32 event;

	for ( event = 0; event < USB2_NOTIFY_EVENTS; event++ )
	{
		if ( ( prefs->Mode[event] & ~USB2_NOTIFY_MASK ) ||
			( prefs->SoundPath[event][USB2_NOTIFY_PATH_SIZE - 1] ) )
		{
			return ( FALSE );
		}
	}

	return ( TRUE );
}

static inline void
USB2_ReadNotificationPrefs( struct DOSIFace *dos, struct ExecIFace *exec, struct USB2_NotificationPrefs *prefs )
{
	static const struct USB2_NotificationPrefs defaults;

	struct
	{
		struct USB2_NotificationPrefs Prefs;
		U8 Extra;
	} data;

	S32 count;
	U32 mode;

	count = USB2_GetBootEnv( dos, USB2_BOOT_ENV( USB2_NOTIFICATION_PREFS_VAR ), (PTR) &data, sizeof( data ),
		GVF_GLOBAL_ONLY | GVF_BINARY_VAR | GVF_DONT_NULL_TERM );

	if ( ( count == sizeof( data.Prefs ) ) && ( USB2_ValidNotificationPrefs( &data.Prefs ) ) )
	{
		exec->CopyMem( &data.Prefs, prefs, sizeof( *prefs ) );

		return;
	}

	mode = USB2_ReadNotifications( dos );

	exec->CopyMem( &defaults, prefs, sizeof( *prefs ) );

	prefs->Mode[USB2_NOTIFY_ADDED] = mode;
	prefs->Mode[USB2_NOTIFY_REMOVED] = mode;
}

#pragma pop_macro("CopyMem")

static inline S32
USB2_ReadPrefs( struct DOSIFace *dos, struct USB2Prefs *prefs )
{
	char text[USB2_PREFS_TEXT_SIZE];
	const char *cursor;
	char *selector;
	S32 parsed[USB2_DEFAULT_COUNT];
	S32 count;
	S32 value;
	S32 current;
	U32 index;
	U32 length;

	for( index = 0; index < USB2_DEFAULT_COUNT; index++ )
	{
		prefs->Units[index] = USB2_UNIT_AUTOMATIC;
	}

	prefs->Audio[0] = 0;
	prefs->Ethernet[0] = 0;

	if ( ! dos )
	{
		return ( FALSE );
	}

	count = USB2_GetEnv( dos, USB2_ENV( USB2_PREFS_VAR ), text, sizeof( text ), GVF_GLOBAL_ONLY );

	current = ( count >= 0 );

	if ( ! current )
	{
		count = USB2_GetEnv( dos, USB2_ENV( USB2_DEFAULTS_VAR ), text, sizeof( text ), GVF_GLOBAL_ONLY );
	}

	if ( ( count <= 0 ) || ( (U32) count >= sizeof( text ) ) )
	{
		return ( FALSE );
	}

	text[count] = 0;
	cursor = text;

	for( index = 0; index < USB2_DEFAULT_COUNT; index++ )
	{
		if ( ( cursor[0] == '-' ) && ( ( cursor[1] == '1' ) || ( ( current ) && ( cursor[1] == '2' ) ) ) )
		{
			value = '0' - cursor[1];
			cursor += 2;
		}
		else
		{
			value = 0;

			if ( ( *cursor < '0' ) || ( *cursor > '9' ) )
			{
				return ( FALSE );
			}

			while( ( *cursor >= '0' ) && ( *cursor <= '9' ) )
			{
				value = value * 10 + *cursor++ - '0';

				if ( value > USB2_MAX_DEFAULT_UNIT )
				{
					return ( FALSE );
				}
			}
		}

		if ( *cursor != ( ( ! current ) && ( index + 1 == USB2_DEFAULT_COUNT ) ? 0 : ' ' ) )
		{
			return ( FALSE );
		}

		parsed[index] = value;
		cursor++;
	}

	if ( current )
	{
		for( index = 0; index < 2; index++ )
		{
			selector = index ? prefs->Ethernet : prefs->Audio;
			length = 0;

			while( ( *cursor ) && ( *cursor != ' ' ) && ( length < USB2_PREF_SELECTOR_SIZE - 1 ) )
			{
				selector[length++] = *cursor++;
			}

			selector[length] = 0;

			if ( ( ! length ) || ( *cursor != ( index ? 0 : ' ' ) ) )
			{
				prefs->Audio[0] = 0;
				prefs->Ethernet[0] = 0;

				return ( FALSE );
			}

			cursor++;
		}
	}

	for( index = 0; index < USB2_DEFAULT_COUNT; index++ )
	{
		prefs->Units[index] = parsed[index];
	}

	return ( current );
}

#endif
