
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "usb2_all.h"

#include <dos/var.h>

// --

SEC_CODE static S32
ValidDevicePrefs( const struct USB2_DevicePrefs *prefs )
{
	const struct USB2_DevicePreference *entry;

	U32 index;

	if ( ( prefs->Version != USB2_DEVICE_PREFS_VERSION ) || ( prefs->Count > USB2_DEVICE_PREFS_MAX ) )
	{
		return ( FALSE );
	}

	if ( ( prefs->Defaults.Compatibility & ~( USB2_COMPAT_BOOT_KEYBOARD | USB2_COMPAT_REPORT_KEYBOARD | USB2_COMPAT_PREFER_BOT ) ) ||
		( prefs->Defaults.Baud > 6000000 ) || ( prefs->Defaults.Parity > USB2_PARITY_EVEN ) ||
		( prefs->Defaults.StopBits > 2 ) || ( prefs->Defaults.ParallelMode > USB2_PARALLEL_MODE_SLOW ) ||
		( prefs->Defaults.ParallelHandshake > USB2_PARALLEL_HANDSHAKE_ACK ) )
	{
		return ( FALSE );
	}

	for ( index = 0; index < USB2_STORAGE_KIND_COUNT; index++ )
	{
		if ( prefs->Defaults.Mount[index] > USB2_STORAGE_READWRITE )
		{
			return ( FALSE );
		}
	}

	for ( index = 0; index < prefs->Count; index++ )
	{
		entry = &prefs->Entries[index];

		if ( ( ( ! USB2_HasUnitIdentity( &entry->Identity ) ) &&
			( ( ! entry->Identity.VendorID ) || ( entry->Identity.Interface ) ) ) ||
			( entry->Identity.Instance ) ||
			( entry->ModelPages & ~( USB2_DEVICE_MODEL_STORAGE | USB2_DEVICE_MODEL_KEYBOARD |
				USB2_DEVICE_MODEL_SERIAL | USB2_DEVICE_MODEL_PARALLEL ) ) ||
			( ( entry->ModelPages ) && ( USB2_HasUnitIdentity( &entry->Identity ) ) ) ||
			( entry->Comment[sizeof( entry->Comment ) - 1] ) ||
			( entry->Identity.Port.Depth > USB2_PORT_PATH_DEPTH ) ||
			( entry->Identity.Port.IsPCI > 1 ) ||
			( ( entry->Identity.SerialLength ) && ( ( entry->Identity.SerialLength < 4 ) ||
				( entry->Identity.SerialLength & 1 ) || ( entry->Identity.Serial[0] != entry->Identity.SerialLength ) ||
				( entry->Identity.Serial[1] != DSCTYPE_String ) ) ) ||
			( entry->Policy.Baud > 6000000 ) ||
			( entry->Policy.Parity > USB2_PARITY_EVEN ) || ( entry->Policy.StopBits > 2 ) ||
			( entry->Policy.ParallelMode > USB2_PARALLEL_MODE_SLOW ) ||
			( entry->Policy.ParallelHandshake > USB2_PARALLEL_HANDSHAKE_ACK ) ||
			( entry->Policy.Mount > USB2_STORAGE_READWRITE ) ||
			( entry->Policy.Compatibility & ~( USB2_COMPAT_KEYBOARD_MASK | USB2_COMPAT_STORAGE_MASK ) ) )
		{
			return ( FALSE );
		}
	}

	return ( TRUE );
}

// --

SEC_CODE S32
USB2_SetDevicePrefs( struct USBBase *usbbase, const struct USB2_DevicePrefs *prefs )
{
	struct USB2_DevicePrefs *copy;
	struct USB2_DevicePrefs *old;

	copy = MEM_ALLOCVEC( sizeof( *copy ), TRUE );

	if ( ! copy )
	{
		return ( FALSE );
	}

	MEM_COPY( (PTR) prefs, copy, sizeof( *copy ) );

	if ( ! ValidDevicePrefs( copy ) )
	{
		MEM_FREEVEC( copy );

		return ( FALSE );
	}

	SEMAPHORE_OBTAIN( &usbbase->usb_DevicePrefsLock );

	old = usbbase->usb_DevicePrefs;
	usbbase->usb_DevicePrefs = copy;

	SEMAPHORE_RELEASE( &usbbase->usb_DevicePrefsLock );

	if ( old )
	{
		MEM_FREEVEC( old );
	}

	return ( TRUE );
}

// --

SEC_CODE void
USB2_GetDevicePrefs( struct USBBase *usbbase, struct USB2_DevicePrefs *prefs )
{
	SEMAPHORE_OBTAIN( &usbbase->usb_DevicePrefsLock );

	if ( usbbase->usb_DevicePrefs )
	{
		MEM_COPY( usbbase->usb_DevicePrefs, prefs, sizeof( *prefs ) );
	}
	else
	{
		MEM_SET( prefs, 0, sizeof( *prefs ) );

		prefs->Version = USB2_DEVICE_PREFS_VERSION;
	}

	SEMAPHORE_RELEASE( &usbbase->usb_DevicePrefsLock );
}

// --

SEC_CODE static S32
MigrateDevicePrefs( struct USBBase *usbbase, struct USB2_DevicePrefs *prefs, S32 length )
{
	struct USB2_DevicePreference *entry;

	U8 record[sizeof( struct USB2_DevicePreference )];
	U8 *old;
	U32 defaults_size;
	U32 offset;
	U32 prefix;
	U32 stride;
	U32 suffix;
	U32 index;

	if ( ( prefs->Version < 1 ) || ( prefs->Version > 3 ) || ( prefs->Count > USB2_DEVICE_PREFS_MAX ) )
	{
		return ( length );
	}

	defaults_size = prefs->Version >= 2 ? offsetof( struct USB2_DeviceDefaults, Baud ) : 0;
	offset = offsetof( struct USB2_DevicePrefs, Defaults ) + defaults_size;
	prefix = offsetof( struct USB2_DevicePreference, Policy ) + offsetof( struct USB2_DevicePolicy, ParallelMode );
	suffix = prefs->Version == 3 ? sizeof( entry->ModelPages ) + sizeof( entry->Comment ) : 0;
	stride = prefix + suffix;

	if ( length != (S32)( offset + prefs->Count * stride ) )
	{
		return ( length );
	}

	old = (U8 *) prefs + offset;

	for ( index = prefs->Count; index; index-- )
	{
		entry = &prefs->Entries[index - 1];

		MEM_COPY( old + ( index - 1 ) * stride, record, stride );

		MEM_SET( entry, 0, sizeof( *entry ) );

		MEM_COPY( record, entry, prefix );

		MEM_COPY( record + prefix, &entry->ModelPages, suffix );

		// Versions 1–3 stored parity as None, Odd, Even starting at zero.
		entry->Policy.Parity = entry->Policy.Baud ? entry->Policy.Parity + USB2_PARITY_NONE : USB2_PARITY_DEFAULT;
	}

	MEM_SET( (U8 *) &prefs->Defaults + defaults_size, 0, sizeof( prefs->Defaults ) - defaults_size );

	prefs->Version = USB2_DEVICE_PREFS_VERSION;

	return ( USB2_DevicePrefsSize( prefs->Count ) );
}

// --

SEC_CODE void
USB2_LoadDevicePrefs( struct USBBase *usbbase )
{
	struct USB2_DevicePrefs *prefs;
	struct DOSIFace *dos;

	BPTR file;
	S32 length;

	dos = usbbase->usb_IDOS;

	prefs = MEM_ALLOCVEC( sizeof( *prefs ), TRUE );

	if ( ! prefs )
	{
		return;
	}

	length = dos->GetVar( USB2_DEVICE_PREFS_VAR, (PTR) prefs, sizeof( *prefs ),
		GVF_GLOBAL_ONLY | GVF_BINARY_VAR | GVF_DONT_NULL_TERM );

	if ( length < 0 )
	{
		file = dos->Open( "SYS:Prefs/Env-Archive/" USB2_DEVICE_PREFS_VAR, MODE_OLDFILE );

		if ( file )
		{
			length = dos->Read( file, prefs, sizeof( *prefs ) );

			dos->Close( file );
		}
	}

	length = MigrateDevicePrefs( usbbase, prefs, length );

	if ( ( length >= (S32) USB2_DevicePrefsSize( 0 ) ) && ( ValidDevicePrefs( prefs ) ) &&
		( length == (S32) USB2_DevicePrefsSize( prefs->Count ) ) )
	{
		SEMAPHORE_OBTAIN( &usbbase->usb_DevicePrefsLock );

		if ( ! usbbase->usb_DevicePrefs )
		{
			usbbase->usb_DevicePrefs = prefs;
			prefs = NULL;
		}

		SEMAPHORE_RELEASE( &usbbase->usb_DevicePrefsLock );
	}

	if ( prefs )
	{
		MEM_FREEVEC( prefs );
	}
}

// --

SEC_CODE static void
ApplyDevicePolicy( struct USB2_DevicePolicy *policy, const struct USB2_DevicePolicy *entry )
{
	if ( entry->Mount )
	{
		policy->Mount = entry->Mount;
	}

	if ( entry->Baud )
	{
		policy->Baud = entry->Baud;
	}

	if ( entry->Parity )
	{
		policy->Parity = entry->Parity;
	}

	if ( entry->StopBits )
	{
		policy->StopBits = entry->StopBits;
	}

	if ( entry->ParallelMode )
	{
		policy->ParallelMode = entry->ParallelMode;
	}

	if ( entry->ParallelHandshake )
	{
		policy->ParallelHandshake = entry->ParallelHandshake;
	}

	if ( entry->Compatibility & USB2_COMPAT_KEYBOARD_MASK )
	{
		policy->Compatibility = ( policy->Compatibility & ~USB2_COMPAT_KEYBOARD_MASK ) |
			( entry->Compatibility & ( USB2_COMPAT_BOOT_KEYBOARD | USB2_COMPAT_REPORT_KEYBOARD ) );
	}

	if ( entry->Compatibility & USB2_COMPAT_STORAGE_MASK )
	{
		policy->Compatibility = ( policy->Compatibility & ~USB2_COMPAT_STORAGE_MASK ) |
			( entry->Compatibility & USB2_COMPAT_STORAGE_MASK );
	}
}

// --

SEC_CODE void
USB2_GetDevicePolicy( struct USBBase *usbbase, const struct USB2UnitIdentity *identity, struct USB2_DevicePolicy *policy,
	struct USB2_DeviceDefaults *defaults )
{
	const struct USB2_DevicePrefs *prefs;

	S32 index;

	MEM_SET( policy, 0, sizeof( *policy ) );

	SEMAPHORE_OBTAIN( &usbbase->usb_DevicePrefsLock );

	prefs = usbbase->usb_DevicePrefs;

	if ( prefs )
	{
		policy->Compatibility = prefs->Defaults.Compatibility;
		policy->Baud = prefs->Defaults.Baud;
		policy->Parity = prefs->Defaults.Parity;
		policy->StopBits = prefs->Defaults.StopBits;
		policy->ParallelMode = prefs->Defaults.ParallelMode;
		policy->ParallelHandshake = prefs->Defaults.ParallelHandshake;

		if ( defaults )
		{
			*defaults = prefs->Defaults;
		}

		index = USB2_FindModelPref( prefs, identity->VendorID, identity->DeviceID );

		if ( index >= 0 )
		{
			ApplyDevicePolicy( policy, &prefs->Entries[index].Policy );
		}

		index = USB2_FindDevicePref( prefs, identity );

		if ( index >= 0 )
		{
			ApplyDevicePolicy( policy, &prefs->Entries[index].Policy );
		}
	}
	else if ( defaults )
	{
		MEM_SET( defaults, 0, sizeof( *defaults ) );
	}

	SEMAPHORE_RELEASE( &usbbase->usb_DevicePrefsLock );
}

// --
