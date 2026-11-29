
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include <devices/serial.h>
#include <devices/usb2.h>
#include <interfaces/usb2port.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <string.h>

// --

#define BAUM_ESCAPE 0x1b
#define BAUM_DISPLAY_DATA 0x01
#define BAUM_MAX_CELLS 84

static const char Version[] __attribute__((used)) = "$VER: USB2Braille 1.0 (29.11.2026)";

enum
{
	ARG_UNIT,
	ARG_CELLS,
	ARG_LISTEN,
	ARG_COUNT
};

// --

static S32
HexDigit( char digit )
{
	if ( ( digit >= '0' ) && ( digit <= '9' ) )
	{
		return ( digit - '0' );
	}

	if ( ( digit >= 'a' ) && ( digit <= 'f' ) )
	{
		return ( digit - 'a' + 10 );
	}

	if ( ( digit >= 'A' ) && ( digit <= 'F' ) )
	{
		return ( digit - 'A' + 10 );
	}

	return ( -1 );
}

// --

static U32
DisplayPacket( const char *cells, U8 *packet )
{
	U32 count;
	U32 length;
	U32 index;
	S32 high;
	S32 low;
	U8 cell;

	count = strlen( cells );

	if ( ( ! count ) || ( count & 1 ) || ( count > BAUM_MAX_CELLS * 2 ) )
	{
		return ( 0 );
	}

	packet[0] = BAUM_ESCAPE;
	packet[1] = BAUM_DISPLAY_DATA;
	length = 2;

	for( index = 0; index < count; index += 2 )
	{
		high = HexDigit( cells[index] );

		low = HexDigit( cells[index + 1] );

		if ( ( high < 0 ) || ( low < 0 ) )
		{
			return ( 0 );
		}

		cell = ( high << 4 ) | low;
		packet[length++] = cell;

		if ( cell == BAUM_ESCAPE )
		{
			packet[length++] = cell;
		}
	}

	return ( length );
}

// --

static S32
Listen( struct IOExtSer *serial, struct MsgPort *port )
{
	struct IOStdReq *io;

	U32 signals;
	U8 byte;
	S32 error;

	io = & serial->IOSer;
	io->io_Command = CMD_READ;
	io->io_Length = 1;
	io->io_Data = & byte;

	for( ;; )
	{
		io->io_Flags = 0;

		SendIO( (PTR) io );

		while( ! CheckIO( (PTR) io ) )
		{
			signals = Wait( ( 1UL << port->mp_SigBit ) | SIGBREAKF_CTRL_C );

			if ( signals & SIGBREAKF_CTRL_C )
			{
				if ( ! CheckIO( (PTR) io ) )
				{
					AbortIO( (PTR) io );
				}

				WaitIO( (PTR) io );

				return ( 0 );
			}
		}

		error = WaitIO( (PTR) io );

		if ( error )
		{
			return ( error );
		}

		if ( io->io_Actual == 1 )
		{
			Printf( "%02lx\n", (U32) byte );

			FFlush( Output() );
		}
	}
}

// --

static S32
Run( struct IOExtSer *serial, struct MsgPort *port, U8 *packet, U32 length, BOOL listen )
{
	struct IOStdReq *io;

	S32 error;

	io = & serial->IOSer;
	serial->io_Baud = 19200;
	serial->io_ReadLen = 8;
	serial->io_WriteLen = 8;
	serial->io_StopBits = 1;
	serial->io_SerFlags = SERF_XDISABLED;
	serial->io_ExtFlags = 0;
	io->io_Command = SDCMD_SETPARAMS;

	error = DoIO( (PTR) io );

	if ( ( ! error ) && ( length ) )
	{
		io->io_Command = CMD_WRITE;
		io->io_Data = packet;
		io->io_Length = length;

		error = DoIO( (PTR) io );

		if ( ( ! error ) && ( io->io_Actual != length ) )
		{
			return ( IOERR_BADLENGTH );
		}
	}

	if ( ( ! error ) && ( listen ) )
	{
		error = Listen( serial, port );
	}

	return ( error );
}

// --

int
main( void )
{
	struct RDArgs *args;
	struct MsgPort *port;
	struct IOExtSer *serial;

	LONG options[ARG_COUNT];
	U8 packet[2 + BAUM_MAX_CELLS * 2];
	U32 length;
	S32 unit;
	S32 error;
	S32 result;

	port = NULL;
	serial = NULL;
	length = 0;
	result = RETURN_FAIL;

	memset( options, 0, sizeof( options ) );

	args = ReadArgs( "UNIT/K/N,CELLS/K,LISTEN/S", options, NULL );

	if ( ! args )
	{
		PrintFault( IoErr(), "USB2Braille" );

		return ( result );
	}

	unit = options[ARG_UNIT] ? *(LONG *) options[ARG_UNIT] : 0;

	if ( options[ARG_CELLS] )
	{
		length = DisplayPacket( (const char *) options[ARG_CELLS], packet );
	}

	if ( ( unit < 0 ) || ( ( options[ARG_CELLS] ) && ( ! length ) ) ||
		( ( ! length ) && ( ! options[ARG_LISTEN] ) ) )
	{
		FPrintf( ErrorOutput(), "Use CELLS with one hex byte per display cell, LISTEN, or both. UNIT defaults to 0.\n" );

		goto bailout;
	}

	port = AllocSysObjectTags( ASOT_PORT, TAG_END );

	if ( ! port )
	{
		goto bailout;
	}

	serial = AllocSysObjectTags( ASOT_IOREQUEST, ASOIOR_Size, sizeof( *serial ), ASOIOR_ReplyPort, port, TAG_END );

	if ( ! serial )
	{
		goto bailout;
	}

	serial->io_SerFlags = SERF_XDISABLED;

	error = OpenDevice( USB2_SERIAL_DEVICE, unit, (PTR) serial, 0 );

	if ( error )
	{
		FPrintf( ErrorOutput(), "Could not open usb2serial.device unit %ld (%ld).\n", unit, error );

		goto bailout;
	}

	if ( ! serial->IOSer.io_Unit )
	{
		CloseDevice( (PTR) serial );

		FPrintf( ErrorOutput(), "No serial device at unit %ld.\n", unit );

		goto bailout;
	}

	error = Run( serial, port, packet, length, options[ARG_LISTEN] != 0 );

	CloseDevice( (PTR) serial );

	if ( error )
	{
		FPrintf( ErrorOutput(), "Baum serial I/O failed (%ld).\n", error );

		goto bailout;
	}

	result = RETURN_OK;

bailout:
	FreeSysObject( ASOT_IOREQUEST, serial );

	FreeSysObject( ASOT_PORT, port );

	FreeArgs( args );

	return ( result );
}

// --
