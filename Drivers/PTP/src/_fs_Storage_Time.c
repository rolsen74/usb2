
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"

// --

U32
_fs_Storage_Time( void )
{
	struct DateStamp now;

	DateStamp( &now );

	return ( (U32)now.ds_Days * 86400U + (U32)now.ds_Minute * 60U + (U32)now.ds_Tick / 50U );
}

// --
