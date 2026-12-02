
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "PCIAudio.h"

// --

#define AK4531_MASTER_LEFT 0x00
#define AK4531_MASTER_RIGHT 0x01
#define AK4531_VOICE_LEFT 0x02
#define AK4531_VOICE_RIGHT 0x03
#define AK4531_OUTPUT_SWITCH_1 0x10
#define AK4531_OUTPUT_SWITCH_2 0x11
#define AK4531_RESET 0x16
#define AK4531_CLOCK 0x17
#define AK4531_VOICE_OUTPUT 0x0c
#define AK4531_VOICE_UNITY 0x06

static BOOL
WaitCodec( struct PCIAudioBase *base, struct DOSIFace *dos )
{
	U32 attempt;
	U32 status;

	for( attempt = 0; attempt < 5; attempt++ )
	{
		status = base->Device->InLong( base->Hardware.Port + ES_STATUS );

		if ( ! ( status & ES_CODEC_BUSY ) )
		{
			return ( TRUE );
		}

		dos->Delay( 1 );
	}

	return ( FALSE );
}

// --

static BOOL
WriteCodec( struct PCIAudioBase *base, struct DOSIFace *dos, U8 reg, U8 value )
{
	if ( ! WaitCodec( base, dos ) )
	{
		return ( FALSE );
	}

	base->Device->OutWord( base->Hardware.Port + ES_CODEC, ( (U16) reg << 8 ) | value );

	return ( TRUE );
}

// --

static BOOL
InitCodec( struct PCIAudioBase *base, struct DOSIFace *dos )
{
	if ( ! WriteCodec( base, dos, AK4531_RESET, 0x02 ) )
	{
		return ( FALSE );
	}

	dos->Delay( 1 );

	if ( ! WriteCodec( base, dos, AK4531_RESET, 0x03 ) )
	{
		return ( FALSE );
	}

	dos->Delay( 1 );

	return ( ( WriteCodec( base, dos, AK4531_CLOCK, 0 ) ) &&
		( WriteCodec( base, dos, AK4531_OUTPUT_SWITCH_1, 0 ) ) &&
		( WriteCodec( base, dos, AK4531_OUTPUT_SWITCH_2, AK4531_VOICE_OUTPUT ) ) &&
		( WriteCodec( base, dos, AK4531_MASTER_LEFT, 0 ) ) &&
		( WriteCodec( base, dos, AK4531_MASTER_RIGHT, 0 ) ) &&
		( WriteCodec( base, dos, AK4531_VOICE_LEFT, AK4531_VOICE_UNITY ) ) &&
		( WriteCodec( base, dos, AK4531_VOICE_RIGHT, AK4531_VOICE_UNITY ) ) &&
		( WaitCodec( base, dos ) ) );
}

// --

static BOOL
SelectIOEndian( struct PCIAudioBase *base )
{
	struct PCIDevice *device;

	U32 port;

	device = base->Device;
	port = base->Hardware.Port + ES_PAGE;

	device->SetEndian( PCI_MODE_LITTLE_ENDIAN );

	device->OutLong( port, ES_PAGE_DAC );

	if ( device->InLong( port ) == ES_PAGE_DAC )
	{
		return ( TRUE );
	}

	// Some PCI bridges already swap port I/O. Only the low page bits are writable.
	device->SetEndian( PCI_MODE_NATIVE_ENDIAN );

	device->OutLong( port, ES_PAGE_DAC );

	return ( device->InLong( port ) == ES_PAGE_DAC );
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

	base->Hardware.Port = PCIAudio_IORange( device, 0, ES_DAC2_FRAME + sizeof( U32 ) );

	if ( ( ! base->Hardware.Port ) || ( ! PCIAudio_AllocateDMA( base ) ) )
	{
		return ( FALSE );
	}

	command = ( base->OriginalCommand | PCI_COMMAND_IO ) & ~PCI_COMMAND_MASTER;
	base->CommandChanged = TRUE;

	device->WriteConfigWord( PCI_COMMAND, command );

	if ( ( ( device->ReadConfigWord( PCI_COMMAND ) & ( PCI_COMMAND_IO | PCI_COMMAND_MASTER ) ) != PCI_COMMAND_IO ) ||
		( ! SelectIOEndian( base ) ) )
	{
		return ( FALSE );
	}

	base->Hardware.Control = ES_CODEC_ENABLE | ( ( ES_CLOCK_SOURCE / PCI_AUDIO_RATE - 2 ) << ES_CLOCK_SHIFT );

	PCIAudio_Stop( base, IOERR_ABORTED );

	if ( base->Fault )
	{
		return ( FALSE );
	}

	device->OutLong( base->Hardware.Port + ES_SERIAL, 0 );

	if ( ! InitCodec( base, dos ) )
	{
		return ( FALSE );
	}

	// Physical ES1370 cards can issue a phantom DMA write.
	base->KeepMasterDisabled = TRUE;

	device->OutLong( base->Hardware.Port + ES_PAGE, ES_PAGE_PHANTOM );

	device->OutLong( base->Hardware.Port + ES_PHANTOM_ADDRESS, base->DMAAddress + ES_RING_BYTES );

	device->OutLong( base->Hardware.Port + ES_PHANTOM_FRAME, 0 );

	device->OutLong( base->Hardware.Port + ES_PAGE, ES_PAGE_DAC );

	device->WriteConfigWord( PCI_COMMAND, command | PCI_COMMAND_MASTER );

	return ( ( device->ReadConfigWord( PCI_COMMAND ) & PCI_COMMAND_MASTER ) != 0 );
}

// --
