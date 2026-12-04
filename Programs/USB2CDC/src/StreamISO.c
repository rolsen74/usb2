
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include <proto/dos.h>
#include <interfaces/usb2cdc.h>
#include <stdio.h>
#include <strings.h>

// --

struct StreamFiles
{
	const char *SendPath;
	const char *ReceivePath;
	BPTR Send;
	BPTR Receive;
	S32 Framed;
};

// --

static S32
CheckOutput( const struct StreamFiles *files )
{
	BPTR input;
	BPTR output;
	S32 distinct;

	if ( ( ! files->SendPath ) || ( ! files->ReceivePath ) )
	{
		return ( TRUE );
	}

	if ( ! strcasecmp( files->SendPath, files->ReceivePath ) )
	{
		fputs( "USB2CDC: choose a separate file for the incoming stream.\n", stderr );

		return ( FALSE );
	}

	output = Lock( files->ReceivePath, ACCESS_READ );

	if ( output )
	{
		input = DupLockFromFH( files->Send );

		distinct = ( input ) && ( SameLock( input, output ) != LOCK_SAME );

		if ( input )
		{
			UnLock( input );
		}

		UnLock( output );

		if ( ! distinct )
		{
			fputs( "USB2CDC: choose a separate file for the incoming stream.\n", stderr );

			return ( FALSE );
		}
	}

	return ( TRUE );
}

// --

static S32
OpenOutput( struct StreamFiles *files )
{
	if ( ! CheckOutput( files ) )
	{
		return ( FALSE );
	}

	files->Receive = Open( files->ReceivePath, MODE_NEWFILE );

	if ( ! files->Receive )
	{
		PrintFault( IoErr(), files->ReceivePath );

		return ( FALSE );
	}

	return ( TRUE );
}

// --

static S32
Produce( PTR user, U8 *record, U32 size )
{
	struct StreamFiles *files;

	U32 filled;
	S32 read;

	if ( ! size )
	{
		return ( USB2_CDC_STREAM_BATCH );
	}

	files = user;
	filled = 0;

	if ( ! files->Send )
	{
		files->Send = Open( files->SendPath, MODE_OLDFILE );

		if ( ! files->Send )
		{
			PrintFault( IoErr(), files->SendPath );

			return ( USB2_CDC_STREAM_ERROR );
		}

		if ( ! CheckOutput( files ) )
		{
			return ( USB2_CDC_STREAM_ERROR );
		}
	}

	while ( filled < size )
	{
		read = Read( files->Send, record + filled, size - filled );

		if ( read < 0 )
		{
			PrintFault( IoErr(), files->SendPath );

			return ( USB2_CDC_STREAM_ERROR );
		}

		if ( ! read )
		{
			if ( ! filled )
			{
				return ( USB2_CDC_STREAM_END );
			}

			fputs( "USB2CDC: the send file ends with a partial isochronous record.\n", stderr );

			return ( USB2_CDC_STREAM_ERROR );
		}

		filled += read;
	}

	return ( USB2_CDC_STREAM_BATCH );
}

// --

static S32
Consume( PTR user, const U8 *record, U32 size )
{
	struct StreamFiles *files;

	U8 header[2];

	files = user;

	if ( ( ! files->Receive ) && ( ! OpenOutput( files ) ) )
	{
		return ( FALSE );
	}

	if ( files->Framed )
	{
		header[0] = size;
		header[1] = size >> 8;

		if ( Write( files->Receive, header, sizeof( header ) ) != sizeof( header ) )
		{
			PrintFault( IoErr(), files->ReceivePath );

			return ( FALSE );
		}
	}

	if ( Write( files->Receive, record, size ) != (S32) size )
	{
		PrintFault( IoErr(), files->ReceivePath );

		return ( FALSE );
	}

	return ( TRUE );
}

// --

S32
StreamISO( struct USB2CDCIFace *cdc, const struct USB2_CDCInfo *target, const struct USB2_CDCCommand *command,
	const char *out_path, const char *in_path )
{
	struct USB2_CDCISOStream callbacks;
	struct StreamFiles files;

	U32 actual;
	S32 result;

	files.SendPath = out_path;
	files.ReceivePath = in_path;
	files.Send = 0;
	files.Receive = 0;
	files.Framed = command->Request == USB2_CDC_STREAM_ATM_FRAMED_IN;
	callbacks.UserData = &files;
	callbacks.Produce = Produce;
	callbacks.Consume = Consume;

	result = cdc->Control( target, command, (U8 *) &callbacks, sizeof( callbacks ), &actual );

	if ( ( ! result ) && ( in_path ) && ( ! files.Receive ) && ( ! OpenOutput( &files ) ) )
	{
		result = USB2_CDC_IO_ERROR;
	}

	if ( files.Send )
	{
		Close( files.Send );
	}

	if ( ( files.Receive ) && ( ! Close( files.Receive ) ) )
	{
		PrintFault( IoErr(), in_path );

		if ( ! result )
		{
			result = USB2_CDC_IO_ERROR;
		}
	}

	if ( ( result ) && ( actual ) )
	{
		fprintf( stderr, "USB2CDC: captured %u complete batches before the stream ended.\n", (unsigned) actual );
	}

	return ( result );
}

// --
