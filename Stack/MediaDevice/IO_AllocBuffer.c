
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "MediaDevice.h"

// --

SEC_CODE PTR
MediaDevice_IO_AllocBuffer( struct USB2MediaIOBufferIFace *Self, U32 size )
{
	struct USB2MediaDevice *base;

	base = (PTR) Self->Data.LibBase;

	return ( Memory_AllocIOBuffer( base->USB, size ) );
}

// --
