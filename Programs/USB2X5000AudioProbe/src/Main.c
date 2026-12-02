
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include <dos/dos.h>
#include <exec/execbase.h>
#include <expansion/pci.h>
#include <interfaces/dos.h>
#include <interfaces/exec.h>
#include <interfaces/expansion.h>
#include <stdint.h>

// --

#define AMD_VENDOR 0x1002
#define RADEON_HDA_DEVICE 0xAAB0
#define CAPE_VERDE_XT 0x683D
#define HDA_CLASS 0x040300
#define PCI_PMCSR_OFFSET 4
#define PCI_PMCSR_STATE_MASK 3
#define HDA_HEADER 0x00
#define HDA_GCTL 0x08
#define HDA_WAKE 0x0C
#define DCE6_DTO_SOURCE 0x016B
#define DCE6_DTO0_PHASE 0x016C
#define DCE6_DTO0_MODULE 0x016D
#define DCE6_AFMT_PACKET_OFFSET ( 0x1C4B - 0x1C0C )

static const char Version[] __attribute__((used)) = "\0$VER: USB2X5000AudioProbe 1.4 (02.12.2026)";

// --

static void
ProbeDisplayRegisters( struct DOSIFace *dos, struct PCIDevice *gpu )
{
	struct PCIResourceRange *range;

	static const ULONG hdmiControl[] = { 0x1C0C, 0x1F0C, 0x420C, 0x450C, 0x480C, 0x4B0C };
	const volatile ULONG *regs;
	ULONG index;
	ULONG control;
	ULONG packet;
	ULONG source;
	ULONG phase;
	ULONG module;

	if ( ! gpu->Lock( PCI_LOCK_SHARED ) )
	{
		dos->PutStr( "The graphics function is locked by another driver. Display reads skipped.\n" );

		return;
	}

	range = NULL;

	if ( ! ( gpu->ReadConfigWord( PCI_COMMAND ) & PCI_COMMAND_MEMORY ) )
	{
		dos->PutStr( "Graphics PCI memory decoding is disabled. Display reads skipped.\n" );

		goto bailout;
	}

	range = gpu->GetResourceRange( 2 );

	if ( ( ! range ) || ( ! ( range->Flags & PCI_RANGE_MEMORY ) ) || ( ! range->BaseAddress ) ||
		( range->BaseAddress & 3 ) ||
		( range->Size < ( hdmiControl[5] + DCE6_AFMT_PACKET_OFFSET + 1 ) * sizeof( *regs ) ) )
	{
		dos->PutStr( "No usable Cape Verde display register window in BAR2.\n" );

		goto bailout;
	}

	dos->Printf( "Graphics BAR2 base $%08lX, %lu bytes.\n", range->BaseAddress, range->Size );

	regs = (const volatile ULONG *) (uintptr_t) range->BaseAddress;
	source = __builtin_bswap32( regs[DCE6_DTO_SOURCE] );
	phase = __builtin_bswap32( regs[DCE6_DTO0_PHASE] );
	module = __builtin_bswap32( regs[DCE6_DTO0_MODULE] );

	dos->Printf( "Display audio clock source $%08lX, phase $%08lX, module $%08lX.\n", source, phase, module );

	for( index = 0; index < sizeof( hdmiControl ) / sizeof( hdmiControl[0] ); index++ )
	{
		control = __builtin_bswap32( regs[hdmiControl[index]] );
		packet = __builtin_bswap32( regs[hdmiControl[index] + DCE6_AFMT_PACKET_OFFSET] );

		dos->Printf( "DIG%lu HDMI control $%08lX, audio packet control $%08lX.\n", index, control, packet );
	}

bailout:
	if ( range )
	{
		gpu->FreeResourceRange( range );
	}

	gpu->Unlock();
}

// --

static void
ProbeGraphics( struct DOSIFace *dos, struct PCIIFace *pci, UBYTE bus, UBYTE slot, BOOL readDisplay )
{
	struct PCIDevice *gpu;

	UWORD vendor;
	UWORD product;

	gpu = pci->FindDeviceTags( FDT_BusNr, bus, FDT_DeviceNr, slot, FDT_FunctionNr, 0, TAG_END );

	if ( gpu )
	{
		vendor = gpu->ReadConfigWord( PCI_VENDOR_ID );

		product = gpu->ReadConfigWord( PCI_DEVICE_ID );

		dos->Printf( "Graphics function %02lX:%02lX.0 is %04lX:%04lX.\n",
			(ULONG) bus, (ULONG) slot, (ULONG) vendor, (ULONG) product );

		if ( readDisplay )
		{
			if ( ( vendor == AMD_VENDOR ) && ( product == CAPE_VERDE_XT ) )
			{
				ProbeDisplayRegisters( dos, gpu );
			}
			else
			{
				dos->PutStr( "Display register probe is limited to Radeon 1002:683D.\n" );
			}
		}

		pci->FreeDevice( gpu );
	}
}

// --

static void
ProbeRegisters( struct DOSIFace *dos, const struct PCIResourceRange *range )
{
	const volatile ULONG *regs;
	ULONG header;
	ULONG control;
	ULONG wake;

	if ( ( ! ( range->Flags & PCI_RANGE_MEMORY ) ) || ( ! range->BaseAddress ) ||
		( range->BaseAddress & 3 ) || ( range->Size < HDA_WAKE + sizeof( ULONG ) ) )
	{
		dos->PutStr( "BAR0 is not a usable memory window. Register reads skipped.\n" );

		return;
	}

	regs = (const volatile ULONG *) (uintptr_t) range->BaseAddress;

	dos->PutStr( "Reading the HDA header with a 32-bit access.\n" );

	header = __builtin_bswap32( regs[HDA_HEADER / sizeof( *regs )] );

	dos->Printf( "HDA header $%08lX, version %lu.%lu, GCAP $%04lX.\n",
		header, header >> 24, ( header >> 16 ) & 0xFF, header & 0xFFFF );

	control = __builtin_bswap32( regs[HDA_GCTL / sizeof( *regs )] );

	wake = __builtin_bswap32( regs[HDA_WAKE / sizeof( *regs )] );

	dos->Printf( "HDA GCTL $%08lX, WAKEEN $%04lX, STATESTS $%04lX.\n",
		control, wake & 0xFFFF, wake >> 16 );
}

// --

static void
ProbeController( struct DOSIFace *dos, struct PCIIFace *pci, struct PCIDevice *hda, BOOL readRegisters, BOOL readDisplay )
{
	struct PCICapability *power;
	struct PCIResourceRange *range;

	ULONG bar;
	ULONG high;
	UBYTE bus;
	UBYTE slot;
	UBYTE function;
	UBYTE revision;
	UWORD subsystem;
	UWORD subvendor;
	UWORD command;
	UWORD pmcsr;
	BOOL awake;

	awake = FALSE;

	hda->GetAddress( &bus, &slot, &function );

	revision = hda->ReadConfigByte( PCI_REVISION_ID );

	subvendor = hda->ReadConfigWord( PCI_SUBSYSTEM_VENDOR_ID );

	subsystem = hda->ReadConfigWord( PCI_SUBSYSTEM_ID );

	dos->Printf( "Radeon HDMI audio %02lX:%02lX.%lX is %04lX:%04lX rev %02lX, subsystem %04lX:%04lX.\n",
		(ULONG) bus, (ULONG) slot, (ULONG) function, (ULONG) AMD_VENDOR, (ULONG) RADEON_HDA_DEVICE,
		(ULONG) revision, (ULONG) subvendor, (ULONG) subsystem );

	ProbeGraphics( dos, pci, bus, slot, readDisplay );

	if ( ! hda->Lock( PCI_LOCK_SHARED ) )
	{
		dos->PutStr( "The HDA function is locked by another driver.\n" );

		return;
	}

	command = hda->ReadConfigWord( PCI_COMMAND );

	bar = hda->ReadConfigLong( PCI_BASE_ADDRESS_0 );

	dos->Printf( "PCI command $%04lX, config BAR0 $%08lX.\n", (ULONG) command, bar );

	if ( ( bar & 7 ) == 4 )
	{
		high = hda->ReadConfigLong( PCI_BASE_ADDRESS_1 );

		dos->Printf( "PCI BAR0 bus address $%08lX%08lX (64-bit BAR).\n", high, bar & ~15UL );
	}

	power = hda->FindCapability( PCI_CAPABILITYID_PM );

	if ( power )
	{
		pmcsr = hda->ReadConfigWord( power->CapOffset + PCI_PMCSR_OFFSET );

		dos->Printf( "PCI PMCSR $%04lX (D%lu).\n", (ULONG) pmcsr, (ULONG) ( pmcsr & PCI_PMCSR_STATE_MASK ) );

		awake = ! ( pmcsr & PCI_PMCSR_STATE_MASK );
	}

	range = hda->GetResourceRange( 0 );

	if ( range )
	{
		dos->Printf( "Expansion BAR0 base $%08lX, physical $%08lX, %lu bytes, flags $%04lX.\n",
			range->BaseAddress, range->Physical, range->Size, range->Flags );

		if ( readRegisters )
		{
			if ( ( awake ) && ( command & PCI_COMMAND_MEMORY ) )
			{
				ProbeRegisters( dos, range );
			}
			else
			{
				dos->PutStr( "HDA needs PCI memory decoding and a confirmed D0 state. Register reads skipped.\n" );
			}
		}

		hda->FreeResourceRange( range );
	}

	hda->Unlock();
}

// --

int
_start( void )
{
	struct ExecBase *sysbase;
	struct ExecIFace *exec;
	struct DOSIFace *dos;
	struct Library *doslib;
	struct Library *expansion;
	struct PCIIFace *pci;
	struct PCIDevice *hda;
	struct RDArgs *args;

	LONG options[2];
	int result;

	// ExecBase is at address 4 in the AmigaOS ABI.
	__asm__ volatile ( "lwz %0,4(0)" : "=r"(sysbase) );
	exec = (struct ExecIFace *) sysbase->MainInterface;

	doslib = exec->OpenLibrary( "dos.library", 50 );

	if ( ! doslib )
	{
		return ( RETURN_FAIL );
	}

	dos = (struct DOSIFace *) exec->GetInterface( doslib, "main", 1, NULL );

	if ( ! dos )
	{
		exec->CloseLibrary( doslib );

		return ( RETURN_FAIL );
	}

	result = RETURN_FAIL;
	options[0] = 0;
	options[1] = 0;

	args = dos->ReadArgs( "REGISTERS/S,DISPLAY/S", options, NULL );

	if ( ! args )
	{
		dos->PutStr( "Usage: USB2X5000AudioProbe [REGISTERS] [DISPLAY]\n" );

		goto bailout;
	}

	dos->FreeArgs( args );

	expansion = exec->OpenLibrary( "expansion.library", 53 );

	if ( ! expansion )
	{
		dos->PutStr( "Could not open expansion.library.\n" );

		goto bailout;
	}

	pci = (struct PCIIFace *) exec->GetInterface( expansion, "pci", 1, NULL );

	if ( ! pci )
	{
		dos->PutStr( "Could not obtain the PCI interface.\n" );

		exec->CloseLibrary( expansion );

		goto bailout;
	}

	hda = pci->FindDeviceTags( FDT_VendorID, AMD_VENDOR, FDT_DeviceID, RADEON_HDA_DEVICE,
		FDT_Class, HDA_CLASS, FDT_ClassMask, 0xFFFFFF, TAG_END );

	if ( hda )
	{
		ProbeController( dos, pci, hda, options[0] != 0, options[1] != 0 );

		pci->FreeDevice( hda );

		result = RETURN_OK;
	}
	else
	{
		dos->PutStr( "No AMD Radeon HDMI audio controller 1002:AAB0 found.\n" );

		result = RETURN_WARN;
	}

	exec->DropInterface( (struct Interface *) pci );

	exec->CloseLibrary( expansion );

bailout:
	exec->DropInterface( (struct Interface *) dos );

	exec->CloseLibrary( doslib );

	return ( result );
}

// --
