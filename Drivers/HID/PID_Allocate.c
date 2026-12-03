
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "usb2_all.h"
#include "HID.h"
#include "PID.h"

// --

SEC_CODE U32
HID_PID_Allocate( struct USBBase *usbbase, struct HIDData *hd, struct USB2_PIDAllocate *allocate, U32 size )
{
	struct USB2_PIDAllocate header;
	const struct HID_ReportLayout *create;
	const struct HID_ReportLayout *load;

	U8 *data;
	U32 result;

	MEM_COPY( allocate, &header, sizeof( header ) );

	if ( ( header.Reserved ) || ( ! header.CreateLength ) || ( ! header.LoadLength ) ||
		( size != sizeof( header ) + header.CreateLength + header.LoadLength ) ||
		( HID_PID_Length( hd, header.CreateID, USB2_PID_FEATURE ) != header.CreateLength ) ||
		( HID_PID_Length( hd, header.LoadID, USB2_PID_FEATURE ) != header.LoadLength ) ||
		( ! HID_Raw_Length( hd, header.CreateID, USB2_PID_FEATURE, TRUE ) ) ||
		( ! HID_Raw_Length( hd, header.LoadID, USB2_PID_FEATURE, FALSE ) ) )
	{
		return ( 0 );
	}

	create = hd->Layouts[header.CreateID];
	load = hd->Layouts[header.LoadID];
	data = allocate->Data;

	if ( ( create->Owner[HID_Report_Feature] != load->Owner[HID_Report_Feature] ) ||
		( create->PIDRole[HID_Report_Feature] != USB2_PID_ROLE_CREATE_EFFECT ) ||
		( load->PIDRole[HID_Report_Feature] != USB2_PID_ROLE_BLOCK_LOAD ) ||
		( ( create->PIDRoleAmbiguous | load->PIDRoleAmbiguous ) & ( 1U << HID_Report_Feature ) ) ||
		( ( header.CreateID ) && ( data[0] != header.CreateID ) ) )
	{
		return ( 0 );
	}

	result = 0;

	// Use a single worker command and reserve EP0 across both reports.
	SEMAPHORE_OBTAIN( &hd->Semaphore );

	if ( HID_PID_Control( usbbase, hd, header.CreateID, USB2_PID_FEATURE, FALSE, data, header.CreateLength ) )
	{
		allocate->Created = TRUE;

		if ( HID_PID_Control( usbbase, hd, header.LoadID, USB2_PID_FEATURE, TRUE, data + header.CreateLength, header.LoadLength ) )
		{
			result = size;
		}
	}

	SEMAPHORE_RELEASE( &hd->Semaphore );

	return ( result );
}

// --
