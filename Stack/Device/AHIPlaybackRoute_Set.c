
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "usb2_all.h"

// --

struct AHIPlaybackWorker
{
	struct AHIPlaybackWorker *Next;
	struct Task *Task;
};

// --

SEC_CODE S32
USB2_SetAHIPlaybackRoute( struct USBBase *usbbase, const struct USB2_AHIPlaybackRouteUpdate *update )
{
	struct USB2_AHIPlaybackRoute *route;
	struct AHIPlaybackWorker **link;
	struct AHIPlaybackWorker *worker;
	struct Task *task;

	S32 result;

	if ( ( update->Endpoint[sizeof( update->Endpoint ) - 1] ) || ( update->Name[sizeof( update->Name ) - 1] ) )
	{
		return ( FALSE );
	}

	task = TASK_FIND();

	route = &usbbase->usb_AHIPlaybackRoute;
	result = FALSE;

	SEMAPHORE_OBTAIN( &usbbase->usb_AHIPlaybackRouteLock );

	link = &usbbase->usb_AHIPlaybackWorkers;

	while( ( *link ) && ( (*link)->Task != task ) )
	{
		link = &(*link)->Next;
	}

	worker = *link;

	switch( update->Action )
	{
		case USB2_AHI_ROUTE_REGISTER:
		{
			if ( worker )
			{
				break;
			}

			worker = MEM_ALLOCVEC( sizeof( *worker ), TRUE );

			if ( ! worker )
			{
				break;
			}

			worker->Task = task;
			*link = worker;

			if ( ! route->Workers )
			{
				route->State = USB2_AHI_ROUTE_STARTING;
			}
			else if ( route->State == USB2_AHI_ROUTE_PENDING )
			{
				route->Target[0] = 0;
				route->TargetName[0] = 0;
				route->State = USB2_AHI_ROUTE_FAILED;
			}

			route->Workers++;
			result = TRUE;
			break;
		}

		case USB2_AHI_ROUTE_REPORT:
		{
			if ( ( worker ) && ( worker == usbbase->usb_AHIPlaybackWorkers ) &&
				( ( update->State == USB2_AHI_ROUTE_PLAYING ) || ( update->State == USB2_AHI_ROUTE_FAILED ) ) &&
				( ( route->State == USB2_AHI_ROUTE_STARTING ) || ( route->State == USB2_AHI_ROUTE_SWITCHING ) ) )
			{
				route->State = update->State;
				route->ActiveUnit = update->Unit;
				route->Target[0] = 0;
				route->TargetName[0] = 0;

				MEM_COPY( (PTR) update->Endpoint, route->Active, sizeof( route->Active ) );

				result = TRUE;
			}
			break;
		}

		case USB2_AHI_ROUTE_REQUEST:
		{
			if ( ( route->Workers == 1 ) && ( route->Active[0] ) && ( update->Endpoint[0] ) &&
				( update->Unit < USB2_AHI_UNIT_COUNT ) && ( update->Unit != 1 ) &&
				( ( route->State == USB2_AHI_ROUTE_PLAYING ) || ( route->State == USB2_AHI_ROUTE_FAILED ) ||
				  ( route->State == USB2_AHI_ROUTE_PENDING ) ) )
			{
				MEM_COPY( (PTR) update->Endpoint, route->Target, sizeof( route->Target ) );

				MEM_COPY( (PTR) update->Name, route->TargetName, sizeof( route->TargetName ) );

				route->Generation++;
				route->TargetPreset = update->Unit;
				route->State = USB2_AHI_ROUTE_PENDING;
				result = TRUE;
			}
			break;
		}

		case USB2_AHI_ROUTE_CLAIM:
		{
			if ( ( worker ) && ( route->Workers == 1 ) && ( route->State == USB2_AHI_ROUTE_PENDING ) &&
				( update->Generation == route->Generation ) )
			{
				route->State = USB2_AHI_ROUTE_SWITCHING;
				result = TRUE;
			}
			break;
		}

		case USB2_AHI_ROUTE_UNREGISTER:
		{
			if ( worker )
			{
				if ( worker == usbbase->usb_AHIPlaybackWorkers )
				{
					route->Target[0] = 0;
					route->TargetName[0] = 0;
					route->Active[0] = 0;

					if ( route->Workers > 1 )
					{
						route->State = USB2_AHI_ROUTE_STARTING;
					}
					else
					{
						route->State = ( ( route->State == USB2_AHI_ROUTE_PENDING ) ||
							( route->State == USB2_AHI_ROUTE_SWITCHING ) ) ? USB2_AHI_ROUTE_FAILED : USB2_AHI_ROUTE_IDLE;
					}
				}

				*link = worker->Next;
				route->Workers--;

				MEM_FREEVEC( worker );

				result = TRUE;
			}
			break;
		}
	}

	SEMAPHORE_RELEASE( &usbbase->usb_AHIPlaybackRouteLock );

	return ( result );
}

// --
