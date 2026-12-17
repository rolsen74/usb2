
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "MediaDevice.h"

// --

SEC_CODE void
MediaDevice_IO_FreeBuffer( struct USB2MediaIOBufferIFace *Self, PTR buffer )
{
	struct USB2MediaDevice *base;

	base = (PTR) Self->Data.LibBase;

	Memory_FreeIOBuffer( base->USB, buffer );
}

// --
