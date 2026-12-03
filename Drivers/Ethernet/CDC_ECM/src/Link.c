
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "All.h"

// --

static void
NCM_LinkNotify( struct devUnit *unit, const U8 *packet, U32 size, U32 packet_max )
{
	U8 *notification;
	U32 index;
	U32 length;
	U32 payload;
	U32 downstream;
	U32 upstream;
	U32 speed;
	U64 bps;
	U8 code;

	notification = unit->unit_NCMNotification;
	length = unit->unit_NCMNotifyLength;

	for( index = 0; index < size; index++ )
	{
		notification[length++] = packet[index];

		if ( length < 8 )
		{
			continue;
		}

		code = notification[1];

		payload = CDC_Get16( notification + 6 );

		if ( ( notification[0] != 0xa1 ) ||
			( CDC_Get16( notification + 4 ) != unit->unit_USBInterface->IFC_Num ) ||
			( ( ( code != 0 ) || ( payload != 0 ) ) &&
			  ( ( code != 0x2a ) || ( payload != 8 ) ) &&
			  ( ( code != 0x2b ) || ( payload != 10 ) ) ) )
		{
			length = 0;

			break;
		}

		if ( length != 8 + payload )
		{
			continue;
		}

		if ( ( ! code ) && ( CDC_Get16( notification + 2 ) <= 1 ) )
		{
			unit->unit_ECMLink = notification[2];

			if ( ! unit->unit_ECMLink )
			{
				unit->unit_NCMLinkBPS = 0;
			}
		}
		else if ( ( code == 0x2a ) && ( ! CDC_Get16( notification + 2 ) ) )
		{
			downstream = CDC_Get32( notification + 8 );

			upstream = CDC_Get32( notification + 12 );

			if ( ( upstream ) && ( ( ! downstream ) || ( upstream < downstream ) ) )
			{
				downstream = upstream;
			}

			unit->unit_NCMLinkBPS = downstream;
		}
		else if ( ( code == 0x2b ) && ( unit->unit_NCMExtended ) &&
			( ! CDC_Get16( notification + 2 ) ) && ( notification[8] <= 1 ) )
		{
			// Extended status reports kbps. Ignore the all-ones configuration marker.
			speed = CDC_Get32( notification + 10 );

			unit->unit_ECMLink = speed != 0;
			unit->unit_NCMLinkBPS = 0;

			if ( ( notification[8] == 1 ) && ( speed != 0xffffffffU ) )
			{
				bps = (U64) speed * 1000;
				unit->unit_NCMLinkBPS = ( bps > 0xffffffffU ) ? 0xffffffffU : (U32) bps;
			}
		}

		length = 0;
	}

	unit->unit_NCMNotifyLength = size < packet_max ? 0 : length;
}

// --

S32
Wired_PHYLink( struct devUnit *unit )
{
	struct USB2_EPResource *notify;
	struct USB2_IORequest *io;

	const U8 *data;
	S32 mbim_notified;

	mbim_notified = FALSE;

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
			if ( unit->unit_CDCSubclass == CDC_SUBCLASS_MBIM )
			{
				MBIM_DrainPending( unit );
			}

			return ( unit->unit_ECMLink );
		}

		if ( IExec->WaitIO( (PTR) io ) )
		{
			unit->unit_NCMNotifyLength = 0;
		}
		else if ( unit->unit_CDCSubclass == CDC_SUBCLASS_NCM )
		{
			if ( io->io_Actual <= notify->EndPointMax )
			{
				NCM_LinkNotify( unit, notify->Buffers[0], io->io_Actual, notify->EndPointMax );
			}
			else
			{
				unit->unit_NCMNotifyLength = 0;
			}
		}
		else if ( io->io_Actual >= 8 )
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
					mbim_notified = TRUE;
				}
			}

			else if ( ( data[0] == 0xa1 ) && ( ! data[1] ) && ( data[2] <= 1 ) && ( ! data[3] ) &&
				( data[4] == unit->unit_USBInterface->IFC_Num ) && ( ! data[5] ) && ( ! data[6] ) && ( ! data[7] ) )
			{
				unit->unit_ECMLink = data[2];
			}
		}
	}

	if ( mbim_notified )
	{
		MBIM_Status( unit );
	}
	else if ( unit->unit_CDCSubclass == CDC_SUBCLASS_MBIM )
	{
		MBIM_DrainPending( unit );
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
