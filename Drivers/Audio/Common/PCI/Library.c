
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "PCIAudio.h"
#include <exec/resident.h>

// --

#define DRIVER_ID PCI_AUDIO_DRIVER " " PCI_AUDIO_VERSION " (02.12.2026)"

struct ExecIFace *IExec;

static const char VersionTag[] __attribute__((used)) = "\0$VER: " DRIVER_ID;

// --

static U32
Obtain( struct Interface *self )
{
	return ( ++self->Data.RefCount );
}

// --

static U32
Release( struct Interface *self )
{
	return ( --self->Data.RefCount );
}

// --

static struct Library *
Open( struct LibraryManagerInterface *self, U32 version )
{
	struct Library *library;

	library = self->Data.LibBase;

	if ( version > library->lib_Version )
	{
		return ( NULL );
	}

	library->lib_OpenCnt++;

	return ( library );
}

// --

static BPTR
Close( struct LibraryManagerInterface *self )
{
	struct Library *library;

	library = self->Data.LibBase;
	library->lib_OpenCnt--;

	return ( 0 );
}

// --

// A published backend and its DMA worker stay resident.
static BPTR
Expunge( struct Interface *self __attribute__((unused)) )
{
	return ( 0 );
}

// --

static struct PCIAudioBase *
Init( struct PCIAudioBase *base, BPTR seglist __attribute__((unused)), struct ExecIFace *exec )
{
	struct Library *expansion;
	struct Library *dosLibrary;
	struct DOSIFace *dos;

	BOOL ready;

	IExec = exec;
	base->Exec = exec;
	base->Library.lib_Node.ln_Type = NT_LIBRARY;
	base->Library.lib_Node.ln_Name = PCI_AUDIO_DRIVER;
	base->Library.lib_Flags = LIBF_SUMUSED | LIBF_CHANGED;
	base->Library.lib_Version = 1;
	base->Library.lib_Revision = PCI_AUDIO_REVISION;
	base->Library.lib_IdString = DRIVER_ID;
	ready = FALSE;
	dosLibrary = NULL;
	dos = NULL;

	exec->InitSemaphore( &base->Lock );

	expansion = exec->OpenLibrary( "expansion.library", 53 );

	if ( expansion )
	{
		base->PCI = (PTR) exec->GetInterface( expansion, "pci", 1, NULL );
	}

	if ( base->PCI )
	{
		dosLibrary = exec->OpenLibrary( "dos.library", 53 );
	}

	if ( dosLibrary )
	{
		dos = (PTR) exec->GetInterface( dosLibrary, "main", 1, NULL );
	}

	if ( dos )
	{
		ready = ( PCIAudio_OpenHardware( base, dos ) ) && ( PCIAudio_StartWorker( base, dos ) );

		exec->DropInterface( (PTR) dos );
	}

	if ( dosLibrary )
	{
		exec->CloseLibrary( dosLibrary );
	}

	if ( ready )
	{
		exec->DebugPrintF( "USB2 Audio: registered %s (%04lx:%04lx) at %lu Hz\n", PCI_AUDIO_TITLE,
			(U32) PCI_AUDIO_VENDOR, (U32) PCI_AUDIO_PRODUCT, (U32) PCI_AUDIO_RATE );

		return ( base );
	}

	PCIAudio_CloseHardware( base );

	if ( base->PCI )
	{
		exec->DropInterface( (PTR) base->PCI );
	}

	if ( expansion )
	{
		exec->CloseLibrary( expansion );
	}

	return ( NULL );
}

// --

static const PTR ManagerVectors[] =
{
	(PTR) Obtain, (PTR) Release, NULL, NULL,
	(PTR) Open, (PTR) Close, (PTR) Expunge, NULL, (PTR) -1
};

static const PTR DeviceVectors[] =
{
	(PTR) Obtain, (PTR) Release, NULL, NULL,
	(PTR) PCIAudio_DeviceOpen, (PTR) PCIAudio_DeviceClose, (PTR) Expunge, NULL,
	(PTR) PCIAudio_BeginIO, (PTR) PCIAudio_AbortIO, (PTR) -1
};

static const struct TagItem ManagerTags[] =
{
	{ MIT_Name, (Tag) "__library" },
	{ MIT_VectorTable, (Tag) ManagerVectors },
	{ MIT_Version, 1 },
	{ TAG_END, 0 }
};

static const struct TagItem DeviceTags[] =
{
	{ MIT_Name, (Tag) "__device" },
	{ MIT_VectorTable, (Tag) DeviceVectors },
	{ MIT_Version, 1 },
	{ TAG_END, 0 }
};

static const PTR Interfaces[] = { (PTR) ManagerTags, (PTR) DeviceTags, NULL };

static const struct TagItem InitTags[] =
{
	{ CLT_DataSize, sizeof( struct PCIAudioBase ) },
	{ CLT_Interfaces, (Tag) Interfaces },
	{ CLT_InitFunc, (Tag) Init },
	{ CLT_NoLegacyIFace, TRUE },
	{ TAG_END, 0 }
};

static struct Resident DriverResident __attribute__((used)) =
{
	.rt_MatchWord = RTC_MATCHWORD,
	.rt_MatchTag = (PTR) &DriverResident,
	.rt_EndSkip = (PTR) ( &DriverResident + 1 ),
	.rt_Flags = RTF_NATIVE | RTF_AUTOINIT,
	.rt_Version = 1,
	.rt_Type = NT_LIBRARY,
	.rt_Name = PCI_AUDIO_DRIVER,
	.rt_IdString = DRIVER_ID,
	.rt_Init = (PTR) InitTags
};

// --

S32
_start( void )
{
	return ( RETURN_FAIL );
}

// --
