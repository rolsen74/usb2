
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/UWB.h"

// --

U32
UWB_GetControllers( struct USB2UWBIFace *Self, struct USB2_UWBInfo *entries, U32 capacity )
{
	struct UWBDriver *base;
	struct Node *node;
	const struct UWBController *controller;

	U32 count;

	base = (PTR) Self->Data.LibBase;
	count = 0;

	IExec->ObtainSemaphore( &base->Lock );

	for ( node = IExec->GetHead( &base->Controllers ); node; node = IExec->GetSucc( node ) )
	{
		controller = (PTR) node;

		if ( ( entries ) && ( count < capacity ) )
		{
			IExec->CopyMem( &controller->Info, &entries[count], sizeof( *entries ) );
		}

		count++;
	}

	IExec->ReleaseSemaphore( &base->Lock );

	return ( count );
}

// --
