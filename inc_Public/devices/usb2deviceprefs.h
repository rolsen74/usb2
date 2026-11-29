
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef DEVICES_USB2DEVICEPREFS_H
#define DEVICES_USB2DEVICEPREFS_H

#include <interfaces/usb2unitidentity.h>
#include <stddef.h>

#define USB2_DEVICE_PREFS_VAR "USB2-DevicePrefs"
#define USB2_DEVICE_PREFS_VERSION 4
#define USB2_DEVICE_PREFS_MAX 64
#define USB2_DEVICE_COMMENT_SIZE 63
#define USB2_DEVICE_MODEL_STORAGE ( 1U << 0 )
#define USB2_DEVICE_MODEL_SERIAL ( 1U << 1 )
#define USB2_DEVICE_MODEL_KEYBOARD ( 1U << 2 )
#define USB2_DEVICE_MODEL_PARALLEL ( 1U << 3 )

enum USB2StorageMount
{
	USB2_STORAGE_AUTO,
	USB2_STORAGE_READONLY,
	USB2_STORAGE_MANUAL,
	USB2_STORAGE_READWRITE
};

enum USB2StorageKind
{
	USB2_STORAGE_DISK,
	USB2_STORAGE_FLOPPY,
	USB2_STORAGE_OPTICAL,
	USB2_STORAGE_KIND_COUNT
};

enum USB2SerialParity
{
	USB2_PARITY_DEFAULT,
	USB2_PARITY_NONE,
	USB2_PARITY_ODD,
	USB2_PARITY_EVEN
};

enum USB2ParallelMode
{
	USB2_PARALLEL_MODE_DEFAULT,
	USB2_PARALLEL_MODE_STANDARD,
	USB2_PARALLEL_MODE_FAST,
	USB2_PARALLEL_MODE_SLOW
};

enum USB2ParallelHandshake
{
	USB2_PARALLEL_HANDSHAKE_DEFAULT,
	USB2_PARALLEL_HANDSHAKE_STANDARD,
	USB2_PARALLEL_HANDSHAKE_ACK
};

#define USB2_COMPAT_BOOT_KEYBOARD ( 1U << 0 )
#define USB2_COMPAT_PREFER_BOT    ( 1U << 1 )
#define USB2_COMPAT_AUTO_KEYBOARD ( 1U << 2 )
#define USB2_COMPAT_AUTO_STORAGE  ( 1U << 3 )
#define USB2_COMPAT_REPORT_KEYBOARD ( 1U << 4 )
#define USB2_COMPAT_KEYBOARD_MASK ( USB2_COMPAT_BOOT_KEYBOARD | USB2_COMPAT_AUTO_KEYBOARD | USB2_COMPAT_REPORT_KEYBOARD )
#define USB2_COMPAT_STORAGE_MASK  ( USB2_COMPAT_PREFER_BOT | USB2_COMPAT_AUTO_STORAGE )

struct USB2_DeviceDefaults
{
	U8 Mount[USB2_STORAGE_KIND_COUNT];
	U8 Compatibility;
	U32 Baud;
	U8 Parity;
	U8 StopBits;
	U8 ParallelMode;
	U8 ParallelHandshake;
};

struct USB2_DevicePolicy
{
	U32 Baud;
	U8 Parity;
	U8 StopBits;
	U8 Mount;
	U8 Compatibility;
	U8 ParallelMode;
	U8 ParallelHandshake;
};

struct USB2_DevicePreference
{
	struct USB2UnitIdentity Identity;
	struct USB2_DevicePolicy Policy;
	U8 ModelPages;
	char Comment[USB2_DEVICE_COMMENT_SIZE];
};

// USB2Tag_Attr_DevicePrefs uses this whole struct at ID 0. The environment
// stores only the header and Count entries, in native AmigaOS format.
struct USB2_DevicePrefs
{
	U32 Version;
	U32 Count;
	struct USB2_DeviceDefaults Defaults;
	struct USB2_DevicePreference Entries[USB2_DEVICE_PREFS_MAX];
};

static inline U8
USB2_StorageDefault( const struct USB2_DeviceDefaults *defaults, U32 kind )
{
	if ( defaults->Mount[kind] )
	{
		return ( defaults->Mount[kind] );
	}

	return ( kind == USB2_STORAGE_DISK ? USB2_STORAGE_READWRITE : USB2_STORAGE_READONLY );
}

static inline S32
USB2_FindModelPref( const struct USB2_DevicePrefs *prefs, U16 vendor, U16 product )
{
	const struct USB2UnitIdentity *identity;

	U32 index;

	for ( index = 0; index < prefs->Count; index++ )
	{
		identity = &prefs->Entries[index].Identity;

		if ( ( ! USB2_HasUnitIdentity( identity ) ) && ( identity->VendorID == vendor ) &&
			( identity->DeviceID == product ) )
		{
			return ( index );
		}
	}

	return ( -1 );
}

static inline U32
USB2_DevicePrefsSize( U32 count )
{
	return ( offsetof( struct USB2_DevicePrefs, Entries ) + count * sizeof( struct USB2_DevicePreference ) );
}

static inline S32
USB2_FindDevicePref( const struct USB2_DevicePrefs *prefs, const struct USB2UnitIdentity *identity )
{
	U32 index;
	S32 match;
	S32 best;
	S32 selected;

	best = 0;
	selected = -1;

	for ( index = 0; index < prefs->Count; index++ )
	{
		match = USB2_MatchUnitIdentity( &prefs->Entries[index].Identity, identity );

		if ( match > best )
		{
			best = match;
			selected = index;
		}
		else if ( ( match ) && ( match == best ) )
		{
			selected = -1;
		}
	}

	return ( selected );
}

#endif
