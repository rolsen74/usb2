
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "usb2_all.h"

// --

SEC_CODE static S32
Read_BOS( struct USBBase *usbbase, struct USB2_IORequest *ioreq, struct USB2_SetupData *sd, U8 *buffer, U32 length )
{
	sd->RequestType = REQTYPE_Read | REQTYPE_Standard | REQTYPE_Device;
	sd->RequestCode = REQCODE_Get_Descriptor;
	sd->Value = LE_SWAP16( DSCTYPE_BOS << 8 );
	sd->Index = 0;
	sd->Length = LE_SWAP16( length );
	ioreq->io_Command = CMD_READ;
	ioreq->io_SetupData = sd;
	ioreq->io_SetupLength = sizeof( *sd );
	ioreq->io_Data = buffer;
	ioreq->io_Length = length;

	IO_DO( ioreq );

	return ( ( ! ioreq->io_Error ) && ( ioreq->io_Actual == length ) &&
		( buffer[0] == 5 ) && ( buffer[1] == DSCTYPE_BOS ) );
}

// --

SEC_CODE static void
__Get_BOS( struct RealFunctionNode *fn, struct USB2_IORequest *ioreq, struct USB2_SetupData *sd,
	struct USBBase *usbbase )
{
	U8 header[5];
	U8 *buffer;
	U32 length;
	U32 timeout;

	timeout = ioreq->io_TimeOut;
	ioreq->io_TimeOut = 250000;

	if ( Read_BOS( usbbase, ioreq, sd, header, sizeof( header ) ) )
	{
		length = header[2] | ( (U32) header[3] << 8 );

		if ( length > sizeof( header ) )
		{
			buffer = MEM_ALLOCIOBUFFER( length, FALSE );

			if ( buffer )
			{
				if ( ( Read_BOS( usbbase, ioreq, sd, buffer, length ) ) &&
					( buffer[2] == header[2] ) && ( buffer[3] == header[3] ) )
				{
					fn->fkt_BOSDescriptor = buffer;
					fn->fkt_BOSSize = length;
				}
				else
				{
					MEM_FREEIOBUFFER( buffer );
				}
			}
		}
	}

	ioreq->io_TimeOut = timeout;
	ioreq->io_Data = NULL;
	ioreq->io_Length = 0;
}

// --
