
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "usb2_all.h"
#include "HID.h"

// --

SEC_CODE U32
HID_PID_Snapshot( struct USBBase *usbbase, USB2_ID id, PTR buffer, U32 capacity, U32 extended )
{
	struct USB2_PIDReport report;
	struct USB2_PIDReportInfo info;
	const struct HID_ReportLayout *layout;
	struct USB2_Node *node;
	struct HIDData *hd;

	U8 *out;
	U32 size;
	U32 number;
	U32 type;
	U32 length;
	U32 width;
	U32 kind;

	out = buffer;
	size = 0;
	width = extended ? sizeof( info ) : sizeof( report );

	SEMAPHORE_OBTAIN( &usbbase->usb_HID_Semaphore );

	for ( node = Header_Head( &usbbase->usb_HID_PID ); node; node = Node_Next( node ) )
	{
		hd = node->un_Data;

		if ( ( id ) && ( id != hd->PID_Interface ) )
		{
			continue;
		}

		for ( number = 0; number < 256; number++ )
		{
			layout = hd->Layouts[number];

			if ( ! layout )
			{
				continue;
			}

			for ( type = extended ? USB2_HID_REPORT_INPUT : USB2_PID_OUTPUT; type <= USB2_PID_FEATURE; type++ )
			{
				if ( type == USB2_HID_REPORT_INPUT )
				{
					length = layout->HasPIDState ? HID_Raw_Length( hd, number, type, FALSE ) : 0;
				}
				else
				{
					length = HID_PID_Length( hd, number, type );
				}

				if ( ! length )
				{
					continue;
				}

				if ( ( out ) && ( capacity >= width ) )
				{
					if ( extended )
					{
						kind = type - USB2_HID_REPORT_INPUT;
						info.InterfaceID = hd->PID_Interface;
						info.Usage = ( layout->PIDRoleAmbiguous & ( 1U << kind ) ) ? 0 : layout->PIDRole[kind];
						info.Length = length;
						info.ReportID = number;
						info.ReportType = type;

						MEM_COPY( &info, out, width );
					}
					else
					{
						MEM_SET( &report, 0, sizeof( report ) );

						report.InterfaceID = hd->PID_Interface;
						report.Length = length;
						report.ReportID = number;
						report.ReportType = type;

						MEM_COPY( &report, out, width );
					}

					out += width;
					capacity -= width;
				}

				size += width;
			}
		}
	}

	SEMAPHORE_RELEASE( &usbbase->usb_HID_Semaphore );

	return ( size );
}

// --

SEC_CODE U32
HID_PID_Pools( struct USBBase *usbbase, USB2_ID id, PTR buffer, U32 capacity, U32 extended )
{
	struct USB2_PIDPool pool;
	struct USB2_PIDPoolInfo info;
	struct HID_ReportLayout *layout;
	struct USB2_Node *node;
	struct HIDData *hd;

	U8 *out;
	U32 size;
	U32 number;
	U32 length;
	U32 width;
	U32 count;
	U32 index;
	U32 valid;

	if ( ! id )
	{
		return ( 0 );
	}

	out = buffer;
	size = 0;
	width = extended ? sizeof( info ) : sizeof( pool );
	count = extended ? USB2_PID_POOL_INFO_FIELD_COUNT : USB2_PID_POOL_FIELD_COUNT;

	SEMAPHORE_OBTAIN( &usbbase->usb_HID_Semaphore );

	for ( node = Header_Head( &usbbase->usb_HID_PID ); node; node = Node_Next( node ) )
	{
		hd = node->un_Data;

		if ( id != hd->PID_Interface )
		{
			continue;
		}

		for ( number = 0; number < 256; number++ )
		{
			length = HID_PID_Length( hd, number, USB2_PID_FEATURE );
			layout = hd->Layouts[number];

			if ( ( ! length ) || ( layout->PIDPoolAmbiguous ) )
			{
				continue;
			}

			MEM_SET( &info, 0, sizeof( info ) );

			valid = FALSE;

			for ( index = 0; index < count; index++ )
			{
				if ( ( layout->PIDPoolSize[index] ) && ( ! ( layout->PIDPoolAmbiguousFields & ( 1U << index ) ) ) )
				{
					info.BitOffset[index] = layout->PIDPoolOffset[index];
					info.BitSize[index] = layout->PIDPoolSize[index];
					valid = TRUE;
				}
			}

			if ( ! valid )
			{
				continue;
			}

			if ( ( out ) && ( capacity >= width ) )
			{
				if ( extended )
				{
					info.ReportID = number;
					info.Length = length;

					MEM_COPY( &info, out, width );
				}
				else
				{
					MEM_SET( &pool, 0, sizeof( pool ) );
					MEM_COPY( info.BitOffset, pool.BitOffset, sizeof( pool.BitOffset ) );
					MEM_COPY( info.BitSize, pool.BitSize, sizeof( pool.BitSize ) );

					pool.ReportID = number;
					pool.Length = length;

					MEM_COPY( &pool, out, width );
				}

				out += width;
				capacity -= width;
			}

			size += width;
		}

		break;
	}

	SEMAPHORE_RELEASE( &usbbase->usb_HID_Semaphore );

	return ( size );
}

// --

SEC_CODE U32
HID_PID_States( struct USBBase *usbbase, USB2_ID id, PTR buffer, U32 capacity )
{
	struct USB2_PIDState state;
	struct HID_ReportLayout *layout;
	struct USB2_Node *node;
	struct HIDData *hd;

	U8 *out;
	U32 size;
	U32 number;

	out = buffer;
	size = 0;

	SEMAPHORE_OBTAIN( &usbbase->usb_HID_Semaphore );

	for ( node = Header_Head( &usbbase->usb_HID_PID ); node; node = Node_Next( node ) )
	{
		hd = node->un_Data;

		if ( ( id ) && ( hd->PID_Interface != id ) )
		{
			continue;
		}

		for ( number = 0; number < 256; number++ )
		{
			layout = hd->Layouts[number];

			if ( ( ! layout ) || ( ! layout->HasPIDState ) )
			{
				continue;
			}

			if ( ( out ) && ( capacity >= sizeof( state ) ) )
			{
				MEM_COPY( &layout->PIDState, &state, sizeof( state ) );
				state.InterfaceID = hd->PID_Interface;
				state.ReportID = number;

				MEM_COPY( &state, out, sizeof( state ) );

				out += sizeof( state );
				capacity -= sizeof( state );
			}

			size += sizeof( state );
		}

		if ( id )
		{
			break;
		}
	}

	SEMAPHORE_RELEASE( &usbbase->usb_HID_Semaphore );

	return ( size );
}

// --
