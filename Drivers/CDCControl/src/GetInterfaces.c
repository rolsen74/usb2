
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/CDC.h"

// --

U32
CDC_GetInterfaces( struct USB2CDCIFace *Self, struct USB2_CDCInfo *entries, U32 capacity )
{
	struct CDCDriver *base;
	struct Node *node;
	const struct CDCInterface *cdc;

	U32 count;

	base = (PTR) Self->Data.LibBase;
	count = 0;

	IExec->ObtainSemaphore( &base->Lock );

	for ( node = IExec->GetHead( &base->Devices ); node; node = IExec->GetSucc( node ) )
	{
		cdc = (PTR) node;

		if ( ( entries ) && ( count < capacity ) )
		{
			IExec->CopyMem( &cdc->Info, &entries[count], sizeof( *entries ) );
		}

		count++;
	}

	IExec->ReleaseSemaphore( &base->Lock );

	return ( count );
}

// --
