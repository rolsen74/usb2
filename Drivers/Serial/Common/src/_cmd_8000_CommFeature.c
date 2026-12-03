
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"

// --

static SEC_CODE S32
ValidCountry( const U8 *descriptor, U16 country )
{
	U32 offset;

	for( offset = 4; offset + 1 < descriptor[0]; offset += 2 )
	{
		if ( country == ( descriptor[offset] | ( (U16) descriptor[offset + 1] << 8 ) ) )
		{
			return ( TRUE );
		}
	}

	return ( FALSE );
}

// --

SEC_CODE void
Serial_Cmd_CommFeature( struct SerialContext *ctx, struct SerialUnit *unit, struct IOExtSer *ioreq )
{
	struct USB2SerialCommFeature feature;
	struct IOStdReq *request;

	U8 bytes[2];
	U8 type;
	U8 code;
	U16 length;
	U16 interface;

	request = &ioreq->IOSer;
	type = REQTYPE_Class | REQTYPE_Interface;
	length = sizeof( bytes );
	request->io_Actual = 0;

	if ( ( ! unit->ACM ) || ( ! ( unit->ACMCapabilities & SERIAL_ACM_COMM_FEATURE ) ) )
	{
		request->io_Error = IOERR_NOCMD;

		goto done;
	}

	if ( ( ! request->io_Data ) || ( request->io_Length != sizeof( feature ) ) )
	{
		request->io_Error = IOERR_BADLENGTH;

		goto done;
	}

	CopyMem( request->io_Data, &feature, sizeof( feature ) );

	if ( ( feature.Selector != USB2SERIAL_ABSTRACT_STATE ) &&
		( ( feature.Selector != USB2SERIAL_COUNTRY_SETTING ) || ( ! unit->ACMCountry ) ) )
	{
		request->io_Error = SerErr_InvParam;

		goto done;
	}

	switch( request->io_Command )
	{
		case USB2SERIAL_CMD_GET_COMM_FEATURE:
		{
			type |= REQTYPE_Read;
			code = 0x03;
			break;
		}

		case USB2SERIAL_CMD_SET_COMM_FEATURE:
		{
			if ( ( feature.Selector == USB2SERIAL_ABSTRACT_STATE ) ?
				( feature.Value & ~( USB2SERIAL_STATE_IDLE | USB2SERIAL_STATE_MULTIPLEXED ) ) :
				( ! ValidCountry( unit->ACMCountry, feature.Value ) ) )
			{
				request->io_Error = SerErr_InvParam;

				goto done;
			}

			code = 0x02;
			bytes[0] = feature.Value;
			bytes[1] = feature.Value >> 8;
			break;
		}

		default:
		{
			code = 0x04;
			length = 0;
			break;
		}
	}

	interface = unit->StartMsg->InterfaceDescriptor->InterfaceNumber;

	if ( ! Serial_Control( ctx, unit, type, code, feature.Selector, interface, length ? bytes : NULL, length ) )
	{
		request->io_Error = SerErr_DevBusy;

		goto done;
	}

	// Publish the result and reply under the same abort exclusion.
	Disable();

	if ( ! ( request->io_Flags & IOSERF_ABORT ) )
	{
		if ( request->io_Command == USB2SERIAL_CMD_GET_COMM_FEATURE )
		{
			feature.Value = bytes[0] | ( (U16) bytes[1] << 8 );

			CopyMem( &feature, request->io_Data, sizeof( feature ) );
		}

		request->io_Actual = length ? sizeof( feature ) : 0;
	}

	Serial_Reply( ctx, ioreq );

	Enable();

	return;

done:
	Serial_Reply( ctx, ioreq );
}

// --
