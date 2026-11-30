
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "DFU.h"

// --

static BOOL
HostDetach( struct DFUTarget *target )
{
	struct USB2_DFUDetach detach;
	struct DFUTarget update;

	const char *error;
	U32 index;

	detach.Registration = target->Reg;

	if ( USB2_Attr_Set( target->Interface.IFC_ID, USB2Tag_Attr_DFUDetach, &detach, sizeof( detach ) ) != sizeof( detach ) )
	{
		FPrintf( ErrorOutput(), "This usb2.device does not provide host-driven DFU detach. Use the updated stack.\n" );

		return ( FALSE );
	}

	switch ( detach.Result )
	{
		case USB2_DFU_DETACH_OK:
		{
			for ( index = 0; DFU_Find( index, 0, DFU_MODE, &update ); index++ )
			{
				if ( update.Interface.FKT_ID == detach.FunctionID )
				{
					Printf( "DFU update mode is available at DEVICE %lu ALT 0 (%04lx:%04lx) on the same USB port.\n", index,
						(U32) LE_SWAP16( update.Device.VendorID ), (U32) LE_SWAP16( update.Device.DeviceID ) );

					return ( TRUE );
				}
			}

			error = "No matching DFU update-mode target was found at ALT 0.";
			break;
		}
		case USB2_DFU_DETACH_BUSY:
			error = "The device or controller is busy. Let its I/O finish and retry.";
			break;
		case USB2_DFU_DETACH_GONE:
			error = "The selected device or its hub port is no longer ready.";
			break;
		case USB2_DFU_DETACH_REQUEST_FAILED:
			error = "The DFU_DETACH request could not be completed.";
			break;
		case USB2_DFU_DETACH_DEADLINE:
			error = "The host could not confirm a port reset within the device's detach window.";
			break;
		case USB2_DFU_DETACH_RESET_FAILED:
			error = "The host could not complete port reset and retire the runtime device.";
			break;
		case USB2_DFU_DETACH_ENUM_FAILED:
			error = "The selected device could not be enumerated after reset.";
			break;
		default:
			error = "Host-driven detach is unavailable for this target. It requires a claimed DFU runtime interface, a USB 1.x or 2.0 link, and a nonzero detach timeout.";
			break;
	}

	FPrintf( ErrorOutput(), "%s\n", error );

	return ( FALSE );
}

// --

BOOL
DFU_Detach( struct DFUTarget *target )
{
	if ( ! ( target->Attributes & DFU_WILL_DETACH ) )
	{
		return ( HostDetach( target ) );
	}

	if ( DFU_Control( target, FALSE, DFU_DETACH, target->DetachTimeout, NULL, 0, FALSE ) < 0 )
	{
		return ( FALSE );
	}

	PutStr( "DFU detach request accepted. List update-mode interfaces after the device re-enumerates.\n" );

	return ( TRUE );
}

// --
