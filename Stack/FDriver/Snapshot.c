
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "usb2_all.h"

// --

SEC_CODE U32
USB2_Driver_Class_Snapshot( struct USBBase *usbbase, PTR buffer, U32 capacity )
{
	struct ExecIFace *IExec;
	struct USB2_FktDriverNode *fdn;
	struct USB2_DeviceNode *device;
	struct USB2_DriverClassRule rule;

	STR title;
	U8 *out;
	U32 length;
	U32 size;

	IExec = usbbase->usb_IExec;
	out = buffer;
	size = 0;

	SEMAPHORE_OBTAIN( &usbbase->usb_FDriver_Semaphore );

	for ( fdn = Header_Head( &usbbase->usb_FDriver_Header ); fdn; fdn = Node_Next( fdn ) )
	{
		MEM_SET( &rule, 0, sizeof( rule ) );

		rule.Priority = fdn->fdn_Pri;
		rule.Class = ( fdn->fdn_Class == FDCLASS_Any ) ? -1 : fdn->fdn_Class;
		rule.SubClass = ( fdn->fdn_SubClass == FDSUBCLASS_Any ) ? -1 : fdn->fdn_SubClass;
		rule.Protocol = ( fdn->fdn_Protocol == FDPROTOCOL_Any ) ? -1 : fdn->fdn_Protocol;
		title = fdn->fdn_Title ? fdn->fdn_Title : fdn->fdn_Driver_Filename;

		if ( title )
		{
			length = MISC_STRLENGTH( title );

			length = MIN( length, sizeof( rule.Title ) - 1 );

			MEM_COPY( title, rule.Title, length );
		}

		device = (PTR)IExec->GetHead( &fdn->fdn_Devices );

		do
		{
			if ( ( out ) && ( capacity >= sizeof( rule ) ) )
			{
				rule.VendorID = device ? device->VendorID : fdn->fdn_VendorID;
				rule.ProductID = device ? device->DeviceID : fdn->fdn_DeviceID;

				MEM_COPY( &rule, out, sizeof( rule ) );

				out += sizeof( rule );
				capacity -= sizeof( rule );
			}

			size += sizeof( rule );
			device = device ? (PTR)IExec->GetSucc( &device->Node ) : NULL;
		}
		while ( device );
	}

	SEMAPHORE_RELEASE( &usbbase->usb_FDriver_Semaphore );

	return ( size );
}

// --
