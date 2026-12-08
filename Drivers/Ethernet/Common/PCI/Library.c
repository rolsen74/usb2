
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "PCIEthernet.h"
#include <exec/resident.h>

// --

#define DRIVER_ID PCI_ETH_DRIVER " 1.0 (08.12.2026)"

struct ExecIFace *IExec;
struct UtilityIFace *IUtility;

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

static struct PCIEthBase *
Init( struct PCIEthBase *base, BPTR seglist __attribute__((unused)), struct ExecIFace *exec )
{
	struct Library *expansion;
	struct Library *utility;
	struct Library *dosLibrary;
	struct DOSIFace *dos;

	BOOL ready;

	IExec = exec;
	base->Library.lib_Node.ln_Type = NT_LIBRARY;
	base->Library.lib_Node.ln_Name = PCI_ETH_DRIVER;
	base->Library.lib_Flags = LIBF_SUMUSED | LIBF_CHANGED;
	base->Library.lib_Version = 1;
	base->Library.lib_Revision = 0;
	base->Library.lib_IdString = DRIVER_ID;
	ready = FALSE;
	dosLibrary = NULL;
	dos = NULL;
	utility = NULL;

	exec->InitSemaphore( &base->Lock );

	exec->NewList( &base->Submissions );

	exec->NewList( &base->Reads );

	exec->NewList( &base->Writes );

	exec->NewList( &base->Events );

	exec->NewList( &base->Multicast );

	exec->NewList( &base->Types );

	expansion = exec->OpenLibrary( "expansion.library", 53 );

	if ( expansion )
	{
		base->PCI = (PTR) exec->GetInterface( expansion, "pci", 1, NULL );
	}

	if ( base->PCI )
	{
		utility = exec->OpenLibrary( "utility.library", 53 );
	}

	if ( utility )
	{
		IUtility = (PTR) exec->GetInterface( utility, "main", 1, NULL );
	}

	if ( IUtility )
	{
		dosLibrary = exec->OpenLibrary( "dos.library", 53 );
	}

	if ( dosLibrary )
	{
		dos = (PTR) exec->GetInterface( dosLibrary, "main", 1, NULL );
	}

	if ( dos )
	{
		ready = ( PCIEth_Claim( base ) ) && ( Controller_Probe( base, dos ) ) &&
			( PCIEth_StartWorker( base, dos ) );

		exec->DropInterface( (PTR) dos );
	}

	if ( dosLibrary )
	{
		exec->CloseLibrary( dosLibrary );
	}

	if ( ready )
	{
		return ( base );
	}

	PCIEth_Release( base );

	if ( IUtility )
	{
		exec->DropInterface( (PTR) IUtility );
	}

	if ( utility )
	{
		exec->CloseLibrary( utility );
	}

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

static const struct TagItem ManagerTags[] =
{
	{ MIT_Name, (Tag) "__library" },
	{ MIT_VectorTable, (Tag) ManagerVectors },
	{ MIT_Version, 1 },
	{ TAG_END, 0 }
};

static const PTR Interfaces[] = { (PTR) ManagerTags, NULL };

static const struct TagItem InitTags[] =
{
	{ CLT_DataSize, sizeof( struct PCIEthBase ) },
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
	.rt_Name = PCI_ETH_DRIVER,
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
