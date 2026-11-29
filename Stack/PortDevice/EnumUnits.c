
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "PortDevice.h"

// --

SEC_CODE void
PortDevice_EnumUnits( struct USB2PortDevice *base, struct IOStdReq *request )
{
	struct USB2PortUnit *unit;
	struct USB2PortUnitInfo entry;

	U8 *buffer;
	U32 count;
	U32 size;

	request->io_Actual = 0;

	if ( request->io_Offset == USB2_PORT_UNIT_LIST_VERSION )
	{
		size = sizeof( entry );
	}
	else if ( request->io_Offset == USB2_UNIT_LIST_VERSION )
	{
		size = sizeof( entry.Unit );
	}
	else
	{
		request->io_Error = IOERR_NOCMD;

		return;
	}

	base->IExec->ObtainSemaphore( & base->Lock );

	count = 0;

	for( unit = base->Units; unit; unit = unit->Next )
	{
		count += ( unit->BeginPort && ! unit->Quiescing );
	}

	request->io_Actual = count * size;

	if ( ( request->io_Actual > request->io_Length ) || ( ( count ) && ( ! request->io_Data ) ) )
	{
		request->io_Error = IOERR_BADLENGTH;
	}
	else
	{
		buffer = request->io_Data;

		for( unit = base->Units; unit; unit = unit->Next )
		{
			if ( ( ! unit->BeginPort ) || ( unit->Quiescing ) )
			{
				continue;
			}

			entry.Unit.Number = unit->Number;
			entry.Unit.Flags = ( ( unit->Opens ) || ( unit->Closing ) ) ? USB2_UNIT_BUSY : 0;

			if ( size == sizeof( entry ) )
			{
				base->IExec->CopyMem( &unit->Identity, &entry.Identity, sizeof( entry.Identity ) );
			}

			base->IExec->CopyMem( &entry, buffer, size );

			buffer += size;
		}
	}

	base->IExec->ReleaseSemaphore( & base->Lock );
}

// --
