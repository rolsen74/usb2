
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "PCIAudio.h"

// --

static BOOL
AcquireCodec( struct PCIAudioBase *base, struct DOSIFace *dos )
{
	U32 attempt;

	for( attempt = 0; attempt < 5; attempt++ )
	{
		if ( ! ( base->Device->InByte( base->Hardware.Native + AC97_CAS ) & 1 ) )
		{
			return ( TRUE );
		}

		dos->Delay( 1 );
	}

	return ( FALSE );
}

// --

static BOOL
ReadCodec( struct PCIAudioBase *base, struct DOSIFace *dos, U32 offset, U16 *value )
{
	if ( ! AcquireCodec( base, dos ) )
	{
		return ( FALSE );
	}

	*value = base->Device->InWord( base->Hardware.Mixer + offset );

	return ( *value != 0xffff );
}

// --

static BOOL
WriteCodec( struct PCIAudioBase *base, struct DOSIFace *dos, U32 offset, U16 value )
{
	if ( ! AcquireCodec( base, dos ) )
	{
		return ( FALSE );
	}

	base->Device->OutWord( base->Hardware.Mixer + offset, value );

	return ( TRUE );
}

// --

static BOOL
CodecReady( struct PCIAudioBase *base, struct DOSIFace *dos, U32 endian )
{
	struct PCIDevice *device;

	U32 attempt;
	U16 value;

	device = base->Device;

	device->SetEndian( endian );

	// Release AC-link cold reset and leave interrupts disabled for polling.
	device->OutLong( base->Hardware.Native + AC97_GLOB_CNT, AC97_COLD_RESET_RELEASE );

	for( attempt = 0; attempt <= 30; attempt++ )
	{
		if ( device->InLong( base->Hardware.Native + AC97_GLOB_STA ) & AC97_PRIMARY_READY )
		{
			if ( ( ReadCodec( base, dos, 0x26, &value ) ) && ( ( value & 0x0e ) == 0x0e ) )
			{
				break;
			}
		}

		dos->Delay( 1 );
	}

	if ( ( attempt > 30 ) || ( ! ReadCodec( base, dos, 0x28, &value ) ) )
	{
		return ( FALSE );
	}

	// Disable variable rates where supported and confirm the posted codec writes.
	if ( value & 1 )
	{
		if ( ( ! WriteCodec( base, dos, 0x2a, 0 ) ) || ( ! ReadCodec( base, dos, 0x2a, &value ) ) ||
			( value & 1 ) )
		{
			return ( FALSE );
		}
	}

	return ( ( WriteCodec( base, dos, 0x02, 0 ) ) &&
		( WriteCodec( base, dos, 0x18, 0 ) ) &&
		( ReadCodec( base, dos, 0x02, &value ) ) && ( ! ( value & 0x8000 ) ) &&
		( ReadCodec( base, dos, 0x18, &value ) ) && ( ! ( value & 0x8000 ) ) );
}

// --

BOOL
PCIAudio_OpenHardware( struct PCIAudioBase *base, struct DOSIFace *dos )
{
	struct PCIDevice *device;

	U16 command;

	if ( ! PCIAudio_Claim( base ) )
	{
		return ( FALSE );
	}

	device = base->Device;

	base->Hardware.Mixer = PCIAudio_IORange( device, 0, 0x80 );

	base->Hardware.Native = PCIAudio_IORange( device, 1, AC97_CAS + 1 );

	if ( ( ! base->Hardware.Mixer ) || ( ! base->Hardware.Native ) || ( ! PCIAudio_AllocateDMA( base ) ) )
	{
		return ( FALSE );
	}

	command = ( base->OriginalCommand | PCI_COMMAND_IO ) & ~PCI_COMMAND_MASTER;
	base->CommandChanged = TRUE;

	device->WriteConfigWord( PCI_COMMAND, command );

	if ( ! ( device->ReadConfigWord( PCI_COMMAND ) & PCI_COMMAND_IO ) )
	{
		return ( FALSE );
	}

	// Some PCI bridges already swap port I/O.
	if ( ( ! CodecReady( base, dos, PCI_MODE_LITTLE_ENDIAN ) ) &&
		( ! CodecReady( base, dos, PCI_MODE_NATIVE_ENDIAN ) ) )
	{
		return ( FALSE );
	}

	PCIAudio_Stop( base, IOERR_ABORTED );

	if ( base->Fault )
	{
		return ( FALSE );
	}

	device->WriteConfigWord( PCI_COMMAND, command | PCI_COMMAND_MASTER );

	return ( ( device->ReadConfigWord( PCI_COMMAND ) & PCI_COMMAND_MASTER ) != 0 );
}

// --
