
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/AV.h"

// --

U32
AV_GetFunctions( struct USB2AVIFace *Self, struct USB2_AVInfo *entries, U32 capacity )
{
	struct AVDriver *base;
	struct Node *node;
	const struct AVFunction *av;

	U32 count;

	base = (PTR) Self->Data.LibBase;
	count = 0;

	IExec->ObtainSemaphore( &base->Lock );

	for ( node = IExec->GetHead( &base->Functions ); node; node = IExec->GetSucc( node ) )
	{
		av = (PTR) node;

		if ( ( entries ) && ( count < capacity ) )
		{
			IExec->CopyMem( &av->Info, &entries[count], sizeof( *entries ) );
		}

		count++;
	}

	IExec->ReleaseSemaphore( &base->Lock );

	return ( count );
}

// --
