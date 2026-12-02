
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "PCIAudio.h"

// --

U32
PCIAudio_IORange( struct PCIDevice *device, U32 index, U32 size )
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

BOOL
PCIAudio_AllocateDMA( struct PCIAudioBase *base )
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

	base->DMA = exec->AllocVecTags( PCI_AUDIO_DMA_BYTES, AVT_Type, MEMF_SHARED, AVT_Contiguous, TRUE,
		AVT_Lock, TRUE, AVT_PhysicalAlignment, PCI_AUDIO_BLOCK_BYTES, AVT_Alignment, PCI_AUDIO_BLOCK_BYTES,
		AVT_ClearWithValue, 0, TAG_END );

	first = 0;
	last = 0;

	if ( base->DMA )
	{
		stack = exec->SuperState();

		first = (U32) mmu->GetPhysicalAddress( base->DMA );

		last = (U32) mmu->GetPhysicalAddress( (U8 *) base->DMA + PCI_AUDIO_DMA_BYTES - 1 );

		if ( stack )
		{
			exec->UserState( stack );
		}
	}

	exec->DropInterface( (PTR) mmu );

	if ( ( ! first ) || ( first % PCI_AUDIO_BLOCK_BYTES ) || ( first > 0xffffffffU - ( PCI_AUDIO_DMA_BYTES - 1 ) ) ||
		( last != first + PCI_AUDIO_DMA_BYTES - 1 ) )
	{
		return ( FALSE );
	}

	base->DMAAddress = first;

	return ( TRUE );
}

// --

BOOL
PCIAudio_Claim( struct PCIAudioBase *base )
{
	struct PCIDevice *device;

	device = base->PCI->FindDeviceTags( FDT_VendorID, PCI_AUDIO_VENDOR, FDT_DeviceID, PCI_AUDIO_PRODUCT, TAG_END );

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

	return ( base->OriginalCommand != 0xffff );
}

// --

void
PCIAudio_CloseHardware( struct PCIAudioBase *base )
{
	U16 command;
	BOOL releaseDMA;

	releaseDMA = TRUE;

	if ( base->Device )
	{
#ifdef PCI_AUDIO_HAS_QUIESCE
		releaseDMA = PCIAudio_Quiesce( base );
#endif

		if ( base->CommandChanged )
		{
			command = base->OriginalCommand;

			if ( ( base->Fault ) || ( base->KeepMasterDisabled ) )
			{
				command &= ~PCI_COMMAND_MASTER;
			}

			base->Device->WriteConfigWord( PCI_COMMAND, command );
		}

		base->Device->Unlock();

		base->PCI->FreeDevice( base->Device );
	}

	if ( ( base->DMA ) && ( releaseDMA ) )
	{
		base->Exec->UnlockMem( base->DMA, PCI_AUDIO_DMA_BYTES );

		base->Exec->FreeVec( base->DMA );
	}
}

// --
