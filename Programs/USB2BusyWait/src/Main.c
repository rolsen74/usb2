
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include <dos/dos.h>
#include <proto/dos.h>
#include <proto/exec.h>

// --

static const char Version[] __attribute__((used)) = "$VER: USB2BusyWait 1.1 (28.11.2026)";

// --

int
main( void )
{
	struct Task *task;
	struct RDArgs *args;

	LONG option;
	LONG priority;
	BYTE previous;

	option = 0;

	args = ReadArgs( "PRI/N", & option, NULL );

	if ( ! args )
	{
		PrintFault( IoErr(), "USB2BusyWait" );

		return ( RETURN_FAIL );
	}

	priority = option ? *(const LONG *) option : -1;

	FreeArgs( args );

	if ( ( priority < -128 ) || ( priority > 127 ) )
	{
		Printf( "PRI must be between -128 and 127.\n" );

		return ( RETURN_FAIL );
	}

	Printf( "Busy-waiting at priority %ld. Press Ctrl+C to stop.\n", priority );

	task = FindTask( NULL );

	previous = SetTaskPri( task, (BYTE) priority );

	while( ! CheckSignal( SIGBREAKF_CTRL_C ) )
	{
	}

	SetTaskPri( task, previous );

	return ( RETURN_OK );
}

// --
