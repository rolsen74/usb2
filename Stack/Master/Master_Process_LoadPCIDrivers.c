
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "usb2_all.h"

// --

SEC_CODE static void
__myProcess_LoadPCIDrivers( struct USBBase *usbbase )
{
	struct ExamineData *entry;
	struct DOSIFace *IDOS;

	PTR context;
	S32 oldwindow;
	S32 error;
	char pattern[64];
	char path[512];

	IDOS = usbbase->usb_IDOS;

	oldwindow = MISC_SETPROCWINDOW( -1 );

	if ( IDOS->ParsePatternNoCase( "pci_#?.Driver", pattern, sizeof( pattern ) ) == -1 )
	{
		goto restore;
	}

	context = IDOS->ObtainDirContextTags( EX_LockInput, usbbase->usb_DriverDirLock,
		EX_MatchString, pattern, EX_DataFields, EXF_TYPE | EXF_NAME, TAG_END );

	if ( ! context )
	{
		USBERROR( "Could not scan for PCI drivers in %s (DOS error %ld)", DRIVERDIR, IDOS->IoErr() );

		goto restore;
	}

	while( ( entry = IDOS->ExamineDir( context ) ) )
	{
		if ( ! EXD_IS_FILE( entry ) )
		{
			continue;
		}

		MEM_COPY( (PTR) DRIVERDIR, path, sizeof( DRIVERDIR ) );

		if ( IDOS->AddPart( path, entry->Name, sizeof( path ) ) )
		{
			// Keep the library resident for any backends registered during open.
			MISC_OPENLIBRARY( path, 0 );
		}
	}

	error = IDOS->IoErr();

	IDOS->ReleaseDirContext( context );

	if ( error != ERROR_NO_MORE_ENTRIES )
	{
		USBERROR( "PCI driver enumeration ended in %s (DOS error %ld)", DRIVERDIR, error );
	}

restore:
	MISC_SETPROCWINDOW( oldwindow );
}

// --
