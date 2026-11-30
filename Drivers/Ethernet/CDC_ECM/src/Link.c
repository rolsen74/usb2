
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "All.h"

// --

S32
Wired_PHYLink( struct devUnit *unit )
{
	struct USB2_EPResource *notify;
	struct USB2_IORequest *io;

	const U8 *data;

	if ( unit->unit_CDCSubclass == CDC_SUBCLASS_RNDIS )
	{
		RNDIS_Keepalive( unit );
	}

	notify = unit->unit_ECMNotify;

	if ( ! notify )
	{
		return ( unit->unit_ECMLink );
	}

	io = notify->IORequests[0];

	if ( unit->unit_ECMPending )
	{
		if ( ! IExec->CheckIO( (PTR) io ) )
		{
			return ( unit->unit_ECMLink );
		}

		if ( ( ! IExec->WaitIO( (PTR) io ) ) && ( io->io_Actual >= 8 ) )
		{
			data = notify->Buffers[0];

			if ( ( unit->unit_CDCSubclass == CDC_SUBCLASS_RNDIS ) &&
				( ( ( CDC_Get32( data ) == 1 ) && ( ! CDC_Get32( data + 4 ) ) ) ||
				( ( data[0] == 0xa1 ) && ( data[1] == 1 ) ) ) )
			{
				RNDIS_Status( unit );
			}
			else if ( unit->unit_CDCSubclass == CDC_SUBCLASS_MBIM )
			{
				if ( ( CDC_Get32( data ) == 0x01a1 ) &&
					( CDC_Get32( data + 4 ) == unit->unit_USBInterface->IFC_Num ) )
				{
					MBIM_Status( unit );
				}
			}
			else if ( ( data[0] == 0xa1 ) && ( ! data[1] ) && ( data[2] <= 1 ) && ( ! data[3] ) &&
				( data[4] == unit->unit_USBInterface->IFC_Num ) && ( ! data[5] ) && ( ! data[6] ) && ( ! data[7] ) )
			{
				unit->unit_ECMLink = data[2];
			}
		}
	}

	io->io_Command = CMD_READ;
	io->io_Data = notify->Buffers[0];
	io->io_Length = notify->EndPointMax;
	io->io_TimeOut = 0;
	unit->unit_ECMPending = TRUE;

	IExec->SendIO( (PTR) io );

	return ( unit->unit_ECMLink );
}

// --
