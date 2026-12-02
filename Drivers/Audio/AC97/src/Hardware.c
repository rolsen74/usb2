
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "AC97.h"

// --

static U32
IORange( struct PCIDevice *device, U32 index, U32 size )
{
	struct PCIResourceRange *range;

	U32 address;

	range = device->GetResourceRange( index );
	address = 0;

	if ( range )
	{
		if ( ( range->Flags & PCI_RANGE_IO ) && ( range->Size >= size ) &&
			( ! ( range->BaseAddress & 1 ) ) && ( range->BaseAddress <= 0xffffffffU - ( size - 1 ) ) )
		{
			address = range->BaseAddress;
		}

		device->FreeResourceRange( range );
	}

	return ( address );
}

// --

static BOOL
AllocateDMA( struct AC97Base *base )
{
	struct MMUIFace *mmu;
	struct ExecIFace *exec;

	PTR stack;
	U32 first;
	U32 last;

	exec = base->Exec;

	mmu = (PTR) exec->GetInterface( exec->Data.LibBase, "mmu", 1, NULL );

	if ( ! mmu )
	{
		return ( FALSE );
	}

	base->DMA = exec->AllocVecTags( AC97_DMA_BYTES, AVT_Type, MEMF_SHARED, AVT_Contiguous, TRUE,
		AVT_Lock, TRUE, AVT_PhysicalAlignment, AC97_BLOCK_BYTES, AVT_Alignment, AC97_BLOCK_BYTES,
		AVT_ClearWithValue, 0, TAG_END );

	first = 0;
	last = 0;

	if ( base->DMA )
	{
		stack = exec->SuperState();

		first = (U32) mmu->GetPhysicalAddress( base->DMA );

		last = (U32) mmu->GetPhysicalAddress( (U8 *) base->DMA + AC97_DMA_BYTES - 1 );

		if ( stack )
		{
			exec->UserState( stack );
		}
	}

	exec->DropInterface( (PTR) mmu );

	if ( ( ! first ) || ( first % AC97_BLOCK_BYTES ) || ( first > 0xffffffffU - ( AC97_DMA_BYTES - 1 ) ) ||
		( last != first + AC97_DMA_BYTES - 1 ) )
	{
		return ( FALSE );
	}

	base->DMAAddress = first;

	return ( TRUE );
}

// --

static BOOL
AcquireCodec( struct AC97Base *base, struct DOSIFace *dos )
{
	U32 attempt;

	for( attempt = 0; attempt < 5; attempt++ )
	{
		if ( ! ( base->Device->InByte( base->Native + AC97_CAS ) & 1 ) )
		{
			return ( TRUE );
		}

		dos->Delay( 1 );
	}

	return ( FALSE );
}

// --

static BOOL
ReadCodec( struct AC97Base *base, struct DOSIFace *dos, U32 offset, U16 *value )
{
	if ( ! AcquireCodec( base, dos ) )
	{
		return ( FALSE );
	}

	*value = base->Device->InWord( base->Mixer + offset );

	return ( *value != 0xffff );
}

// --

static BOOL
WriteCodec( struct AC97Base *base, struct DOSIFace *dos, U32 offset, U16 value )
{
	if ( ! AcquireCodec( base, dos ) )
	{
		return ( FALSE );
	}

	base->Device->OutWord( base->Mixer + offset, value );

	return ( TRUE );
}

// --

static BOOL
CodecReady( struct AC97Base *base, struct DOSIFace *dos )
{
	struct PCIDevice *device;

	U32 attempt;
	U16 value;

	device = base->Device;

	// Deassert AC-link cold reset and leave interrupts disabled for polling.
	device->OutLong( base->Native + AC97_GLOB_CNT, AC97_COLD_RESET_RELEASE );

	for( attempt = 0; attempt <= 30; attempt++ )
	{
		if ( device->InLong( base->Native + AC97_GLOB_STA ) & AC97_PRIMARY_READY )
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
AC97_OpenHardware( struct AC97Base *base, struct DOSIFace *dos )
{
	struct PCIDevice *device;

	U16 command;

	device = base->PCI->FindDeviceTags( FDT_VendorID, AC97_VENDOR, FDT_DeviceID, AC97_PRODUCT, TAG_END );

	if ( ! device )
	{
		return ( FALSE );
	}

	if ( ! device->Lock( PCI_LOCK_EXCLUSIVE ) )
	{
		base->PCI->FreeDevice( device );

		return ( FALSE );
	}

	base->Device = device;
	base->OriginalCommand = device->ReadConfigWord( PCI_COMMAND );

	if ( base->OriginalCommand == 0xffff )
	{
		return ( FALSE );
	}

	base->Mixer = IORange( device, 0, 0x80 );

	base->Native = IORange( device, 1, AC97_CAS + 1 );

	if ( ( ! base->Mixer ) || ( ! base->Native ) || ( ! AllocateDMA( base ) ) )
	{
		return ( FALSE );
	}

	device->SetEndian( PCI_MODE_LITTLE_ENDIAN );

	command = ( base->OriginalCommand | PCI_COMMAND_IO ) & ~PCI_COMMAND_MASTER;
	base->CommandChanged = TRUE;

	device->WriteConfigWord( PCI_COMMAND, command );

	if ( ! ( device->ReadConfigWord( PCI_COMMAND ) & PCI_COMMAND_IO ) )
	{
		return ( FALSE );
	}

	if ( ! CodecReady( base, dos ) )
	{
		return ( FALSE );
	}

	AC97_Stop( base, IOERR_ABORTED );

	if ( base->Fault )
	{
		return ( FALSE );
	}

	device->WriteConfigWord( PCI_COMMAND, command | PCI_COMMAND_MASTER );

	return ( ( device->ReadConfigWord( PCI_COMMAND ) & PCI_COMMAND_MASTER ) != 0 );
}

// --

void
AC97_CloseHardware( struct AC97Base *base )
{
	U16 command;

	if ( base->Device )
	{
		if ( base->CommandChanged )
		{
			command = base->Fault ? base->OriginalCommand & ~PCI_COMMAND_MASTER : base->OriginalCommand;

			base->Device->WriteConfigWord( PCI_COMMAND, command );
		}

		base->Device->Unlock();

		base->PCI->FreeDevice( base->Device );
	}

	if ( base->DMA )
	{
		base->Exec->UnlockMem( base->DMA, AC97_DMA_BYTES );

		base->Exec->FreeVec( base->DMA );
	}
}

// --
