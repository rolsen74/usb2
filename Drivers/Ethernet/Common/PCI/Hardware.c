
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "PCIEthernet.h"

// --

SEC_CODE BOOL
PCIEth_Claim( struct PCIEthBase *base )
{
	struct PCIDevice *device;

	device = base->PCI->FindDeviceTags( FDT_VendorID, PCI_ETH_VENDOR, FDT_DeviceID, PCI_ETH_PRODUCT, TAG_END );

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

SEC_CODE BOOL
PCIEth_MapBAR( struct PCIEthBase *base, U32 bar, U32 bytes )
{
	struct PCIDevice *device;
	struct PCIResourceRange *range;

	U16 command;

	device = base->Device;

	range = device->GetResourceRange( bar );

	if ( ! range )
	{
		return ( FALSE );
	}

	if ( ( ! ( range->Flags & PCI_RANGE_IO ) ) && ( range->Size >= bytes ) &&
		( range->BaseAddress ) && ( ! ( range->BaseAddress & 3 ) ) &&
		( range->BaseAddress <= 0xffffffffU - ( bytes - 1 ) ) )
	{
		base->Registers = (PTR) range->BaseAddress;
	}

	device->FreeResourceRange( range );

	if ( ! base->Registers )
	{
		return ( FALSE );
	}

	command = ( base->OriginalCommand | PCI_COMMAND_MEMORY ) & ~PCI_COMMAND_MASTER;
	base->CommandChanged = TRUE;

	device->WriteConfigWord( PCI_COMMAND, command );

	command = device->ReadConfigWord( PCI_COMMAND );

	return ( ( command & ( PCI_COMMAND_MEMORY | PCI_COMMAND_MASTER ) ) == PCI_COMMAND_MEMORY );
}

// --

SEC_CODE BOOL
PCIEth_AllocateDMA( struct PCIEthBase *base, U32 bytes )
{
	struct MMUIFace *mmu;

	PTR stack;
	U32 first;
	U32 last;
	BOOL ready;

	base->DMA = IExec->AllocVecTags( bytes, AVT_Type, MEMF_SHARED, AVT_Contiguous, TRUE,
		AVT_Lock, TRUE, AVT_PhysicalAlignment, ETH_DMA_ALIGN, AVT_Alignment, ETH_DMA_ALIGN,
		AVT_ClearWithValue, 0, TAG_END );

	if ( ! base->DMA )
	{
		return ( FALSE );
	}

	mmu = (PTR) IExec->GetInterface( IExec->Data.LibBase, "mmu", 1, NULL );

	if ( ! mmu )
	{
		return ( FALSE );
	}

	stack = IExec->SuperState();

	first = (U32) mmu->GetPhysicalAddress( base->DMA );

	last = (U32) mmu->GetPhysicalAddress( base->DMA + bytes - 1 );

	ready = ( first ) && ( ! ( first & ( ETH_DMA_ALIGN - 1 ) ) ) &&
		( first <= 0xffffffffU - ( bytes - 1 ) ) && ( last == first + bytes - 1 );

	if ( ready )
	{
		// Adjacent ring entries can belong to the controller and CPU at once.
		IExec->CacheClearE( base->DMA, bytes, CACRF_ClearD );

		mmu->SetMemoryAttrs( base->DMA, bytes, MEMATTRF_READ_WRITE | MEMATTRF_CACHEINHIBIT );

		IExec->CacheClearE( base->DMA, bytes, CACRF_InvalidateD );

		base->DMAAddress = first;
	}

	if ( stack )
	{
		IExec->UserState( stack );
	}

	IExec->DropInterface( (PTR) mmu );

	return ( ready );
}

// --

SEC_CODE BOOL
PCIEth_EnableDMA( struct PCIEthBase *base )
{
	U16 command;

	command = base->OriginalCommand | PCI_COMMAND_MEMORY | PCI_COMMAND_MASTER;

	base->Device->WriteConfigWord( PCI_COMMAND, command );

	command = base->Device->ReadConfigWord( PCI_COMMAND );

	return ( ( command != 0xffff ) && ( command & PCI_COMMAND_MASTER ) );
}

// --

SEC_CODE BOOL
PCIEth_DisableDMA( struct PCIEthBase *base )
{
	U16 command;

	command = ( base->OriginalCommand | PCI_COMMAND_MEMORY ) & ~PCI_COMMAND_MASTER;

	base->Device->WriteConfigWord( PCI_COMMAND, command );

	command = base->Device->ReadConfigWord( PCI_COMMAND );

	return ( ! ( command & PCI_COMMAND_MASTER ) );
}

// --

SEC_CODE void
PCIEth_Release( struct PCIEthBase *base )
{
	if ( base->Device )
	{
		// Startup failure can only reach here before Controller_Start enables DMA.
		if ( base->CommandChanged )
		{
			base->Device->WriteConfigWord( PCI_COMMAND, base->OriginalCommand & ~PCI_COMMAND_MASTER );
		}

		base->Device->Unlock();

		base->PCI->FreeDevice( base->Device );
	}

	if ( base->DMA )
	{
		// FreeVec releases the allocation's AVT_Lock.
		IExec->FreeVec( base->DMA );
	}
}

// --
