
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "TMC.h"
#include <time.h>

// --

U64
TMC_Now( void )
{
	struct timespec now;

	if ( clock_gettime( CLOCK_MONOTONIC, &now ) )
	{
		return ( 0 );
	}

	return ( (U64) now.tv_sec * 1000000 + now.tv_nsec / 1000 + 1 );
}

// --

U32
TMC_TimeLeft( U64 deadline )
{
	U64 now;

	now = TMC_Now();

	return ( ( now ) && ( now < deadline ) ? deadline - now : 0 );
}

// --
