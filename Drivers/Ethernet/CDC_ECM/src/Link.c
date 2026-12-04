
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
CDC_LinkNotify( struct devUnit *unit, const U8 *packet, U32 size, U32 packet_max )
{
	U8 *notification;
	U32 index;
	U32 length;
	U32 payload;
	U32 downstream;
	U32 upstream;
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
			  ( ( code != 1 ) || ( payload != 0 ) || ( ! unit->unit_NCMExternal ) ) &&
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
		else if ( ( code == 1 ) && ( ! CDC_Get16( notification + 2 ) ) )
		{
			unit->unit_NCMResponseCount++;

			SignalSanaEvent( unit, S2EVENT_CONFIGCHANGED );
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
			NCM_UpdateMedium( unit, notification + 8 );
		}

		length = 0;
	}

	unit->unit_NCMNotifyLength = size < packet_max ? 0 : length;
}

// --

static S32
MBIM_ResponseAvailable( struct devUnit *unit, struct USB2_IORequest *io )
{
	const U8 *data;

	if ( io->io_Actual != 8 )
	{
		return ( FALSE );
	}

	data = unit->unit_ECMNotify->Buffers[0];

	return ( ( CDC_Get32( data ) == 0x01a1 ) &&
		( CDC_Get32( data + 4 ) == unit->unit_USBInterface->IFC_Num ) );
}

// --

void
CDC_StopNotify( struct devUnit *unit )
{
	struct USB2_IORequest *io;
	S32 error;

	if ( ! unit->unit_ECMPending )
	{
		return;
	}

	io = unit->unit_ECMNotify->IORequests[0];

	if ( ! IExec->CheckIO( (PTR) io ) )
	{
		IExec->AbortIO( (PTR) io );
	}

	error = IExec->WaitIO( (PTR) io );

	unit->unit_ECMPending = FALSE;
	unit->unit_NCMNotifyLength = 0;

	if ( unit->unit_CDCSubclass == CDC_SUBCLASS_MBIM )
	{
		if ( ( ! error ) && ( MBIM_ResponseAvailable( unit, io ) ) )
		{
			MBIM_Status( unit );
		}
		else
		{
			MBIM_DrainPending( unit );
		}
	}
}

// --

S32
Wired_PHYLink( struct devUnit *unit )
{
	struct USB2_EPResource *notify;
	struct USB2_IORequest *io;

	const U8 *data;
	S32 mbim_notified;
	S32 rndis_notified;
	S32 error;

	mbim_notified = FALSE;
	rndis_notified = FALSE;

	if ( CDC_PowerPaused( unit ) )
	{
		return ( FALSE );
	}

	notify = unit->unit_ECMNotify;

	if ( ( ! notify ) || ( unit->unit_RNDISNotifyDisabled ) )
	{
		if ( unit->unit_CDCSubclass == CDC_SUBCLASS_RNDIS )
		{
			RNDIS_Service( unit, FALSE );
		}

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

				MBIM_UpdateLink( unit );
			}

			else if ( unit->unit_CDCSubclass == CDC_SUBCLASS_RNDIS )
			{
				RNDIS_Service( unit, FALSE );
			}

			return ( unit->unit_ECMLink );
		}

		unit->unit_ECMPending = FALSE;

		error = IExec->WaitIO( (PTR) io );

		if ( error )
		{
			unit->unit_NCMNotifyLength = 0;

			if ( unit->unit_CDCSubclass == CDC_SUBCLASS_RNDIS )
			{
				if ( error == USB2Err_Host_Stall )
				{
					unit->unit_RNDISNotifyDisabled = TRUE;
				}

				RNDIS_NotificationReady( unit, TRUE );

				RNDIS_Service( unit, FALSE );

				return ( unit->unit_ECMLink );
			}
		}
		else if ( ( unit->unit_CDCSubclass == CDC_SUBCLASS_NCM ) ||
			( unit->unit_CDCSubclass == CDC_SUBCLASS_ECM ) )
		{
			if ( io->io_Actual <= notify->EndPointMax )
			{
				CDC_LinkNotify( unit, notify->Buffers[0], io->io_Actual, notify->EndPointMax );
			}
			else
			{
				unit->unit_NCMNotifyLength = 0;
			}
		}
		else if ( io->io_Actual >= 8 )
		{
			data = notify->Buffers[0];

			if ( ( unit->unit_CDCSubclass == CDC_SUBCLASS_RNDIS ) && ( io->io_Actual <= notify->EndPointMax ) &&
				( RNDIS_ResponseAvailable( data, io->io_Actual ) ) )
			{
				rndis_notified = TRUE;
			}
			else if ( unit->unit_CDCSubclass == CDC_SUBCLASS_MBIM )
			{
				mbim_notified = MBIM_ResponseAvailable( unit, io );
			}
		}
		if ( ( unit->unit_CDCSubclass == CDC_SUBCLASS_RNDIS ) && ( ! rndis_notified ) )
		{
			RNDIS_NotificationReady( unit, TRUE );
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

	if ( unit->unit_CDCSubclass == CDC_SUBCLASS_MBIM )
	{
		MBIM_UpdateLink( unit );
	}

	if ( ( unit->unit_CDCSubclass == CDC_SUBCLASS_RNDIS ) && ( ! RNDIS_NotificationReady( unit, FALSE ) ) )
	{
		RNDIS_Service( unit, rndis_notified );

		return ( unit->unit_ECMLink );
	}

	io->io_Command = CMD_READ;
	io->io_Data = notify->Buffers[0];
	io->io_Length = notify->EndPointMax;
	io->io_TimeOut = 0;
	unit->unit_ECMPending = TRUE;

	IExec->SendIO( (PTR) io );

	if ( unit->unit_CDCSubclass == CDC_SUBCLASS_RNDIS )
	{
		RNDIS_Service( unit, rndis_notified );
	}

	return ( unit->unit_ECMLink );
}

// --
