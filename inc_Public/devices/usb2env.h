/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef DEVICES_USB2ENV_H
#define DEVICES_USB2ENV_H

#include <dos/errors.h>
#include <dos/var.h>
#include <interfaces/dos.h>

#define USB2_ENV_DIR "USB2"
#define USB2_ENV_PREFIX USB2_ENV_DIR "/"
#define USB2_ENV(name) USB2_ENV_PREFIX name
#define USB2_ENV_ARCHIVE "SYS:Prefs/Env-Archive/"
#define USB2_BOOT_ENV(name) USB2_ENV( name ), USB2_ENV_ARCHIVE USB2_ENV( name ), USB2_ENV_ARCHIVE name

#pragma push_macro("GetVar")
#undef GetVar
#pragma push_macro("IoErr")
#undef IoErr
#pragma push_macro("Open")
#undef Open
#pragma push_macro("Read")
#undef Read
#pragma push_macro("Close")
#undef Close
#pragma push_macro("Lock")
#undef Lock
#pragma push_macro("UnLock")
#undef UnLock
#pragma push_macro("CreateDir")
#undef CreateDir
#pragma push_macro("SetVar")
#undef SetVar

static inline BOOL
USB2_EnvMissing( struct DOSIFace *dos, LONG count )
{
	LONG error;

	if ( count >= 0 )
	{
		return ( FALSE );
	}

	error = dos->IoErr();

	return ( ( error == ERROR_OBJECT_NOT_FOUND ) || ( error == ERROR_DIR_NOT_FOUND ) );
}

static inline LONG
USB2_GetEnv( struct DOSIFace *dos, CONST_STRPTR name, STRPTR buffer, LONG size, ULONG flags )
{
	LONG count;

	count = dos->GetVar( name, buffer, size, flags );

	if ( USB2_EnvMissing( dos, count ) )
	{
		count = dos->GetVar( name + sizeof( USB2_ENV_PREFIX ) - 1, buffer, size, flags );
	}

	return ( count );
}

static inline LONG
USB2_GetRenamedEnv( struct DOSIFace *dos, CONST_STRPTR name, CONST_STRPTR oldName, STRPTR buffer, LONG size, ULONG flags )
{
	LONG count;

	count = dos->GetVar( name, buffer, size, flags );

	if ( USB2_EnvMissing( dos, count ) )
	{
		count = USB2_GetEnv( dos, oldName, buffer, size, flags );
	}

	return ( count );
}

static inline LONG
USB2_ReadEnvArchive( struct DOSIFace *dos, CONST_STRPTR path, STRPTR buffer, LONG size )
{
	BPTR file;
	LONG count;

	file = dos->Open( path, MODE_OLDFILE );

	if ( ! file )
	{
		return ( -1 );
	}

	count = dos->Read( file, buffer, size );

	dos->Close( file );

	return ( count );
}

static inline LONG
USB2_GetBootEnv( struct DOSIFace *dos, CONST_STRPTR name, CONST_STRPTR archive, CONST_STRPTR legacyArchive,
	STRPTR buffer, LONG size, ULONG flags )
{
	LONG count;

	count = dos->GetVar( name, buffer, size, flags );

	// Full boot can run before the saved variables have been restored to ENV:.
	if ( count < 0 )
	{
		count = USB2_ReadEnvArchive( dos, archive, buffer, size );
	}

	if ( count < 0 )
	{
		count = dos->GetVar( name + sizeof( USB2_ENV_PREFIX ) - 1, buffer, size, flags );
	}

	if ( count < 0 )
	{
		count = USB2_ReadEnvArchive( dos, legacyArchive, buffer, size );
	}

	return ( count );
}

static inline BOOL
USB2_EnsureEnvDir( struct DOSIFace *dos, CONST_STRPTR path )
{
	BPTR lock;

	lock = dos->Lock( path, ACCESS_READ );

	if ( ! lock )
	{
		lock = dos->CreateDir( path );

		if ( ! lock )
		{
			// Another USB2 component may have just created the directory.
			lock = dos->Lock( path, ACCESS_READ );

			if ( ! lock )
			{
				return ( FALSE );
			}
		}
	}

	dos->UnLock( lock );

	return ( TRUE );
}

static inline LONG
USB2_SetEnv( struct DOSIFace *dos, CONST_STRPTR name, CONST_STRPTR buffer, LONG size, ULONG flags )
{
	if ( ! USB2_EnsureEnvDir( dos, "ENV:" USB2_ENV_DIR ) )
	{
		return ( FALSE );
	}

	if ( ( flags & GVF_SAVE_VAR ) && ( ! USB2_EnsureEnvDir( dos, "ENVARC:" USB2_ENV_DIR ) ) )
	{
		return ( FALSE );
	}

	return ( dos->SetVar( name, buffer, size, flags ) );
}

#pragma pop_macro("SetVar")
#pragma pop_macro("CreateDir")
#pragma pop_macro("UnLock")
#pragma pop_macro("Lock")
#pragma pop_macro("Close")
#pragma pop_macro("Read")
#pragma pop_macro("Open")
#pragma pop_macro("IoErr")
#pragma pop_macro("GetVar")

#endif
