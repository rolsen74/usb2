
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "DFU.h"
#include <string.h>

// --

struct USB2IFace *IUSB2;

static const char Version[] __attribute__((used)) = "$VER: USB2DFU 1.0 (29.11.2026)";

enum
{
	ARG_DOWNLOAD,
	ARG_UPLOAD,
	ARG_DEVICE,
	ARG_ALT,
	ARG_COUNT
};

// --

static S32
ListTargets( U8 alternate )
{
	struct DFUTarget target;

	U32 index;

	for( index = 0; DFU_Find( index, alternate, & target ); index++ )
	{
		Printf( "%lu  %04lx:%04lx  interface %lu  alt %lu  transfer %lu  attributes $%02lx\n", index,
			(U32) LE_SWAP16( target.Device.VendorID ), (U32) LE_SWAP16( target.Device.DeviceID ),
			target.Interface.IFC_Num, (U32) alternate, (U32) target.TransferSize, (U32) target.Attributes );
	}

	if ( ! index )
	{
		Printf( "No interfaces in DFU mode with alternate setting %lu.\n", (U32) alternate );
	}

	return ( RETURN_OK );
}

// --

static S32
RunTarget( U32 index, U8 alternate, const char *path, BOOL upload )
{
	struct DFUTarget target;
	struct Message *message;

	S32 result;

	if ( ! DFU_Find( index, alternate, & target ) )
	{
		FPrintf( ErrorOutput(), "No DFU target at index %lu.\n", index );

		return ( RETURN_FAIL );
	}

	target.Reg = USB2_Reg_RegisterTags( USB2Tag_Reg_InterfaceID, & target.Interface.IFC_ID,
		USB2Tag_Reg_Title, "USB2DFU target", TAG_END );

	if ( ! target.Reg )
	{
		FPrintf( ErrorOutput(), "Could not claim the DFU interface.\n" );

		return ( RETURN_FAIL );
	}

	result = RETURN_FAIL;

	if ( ! USB2_Ifc_SetAlt( target.Reg, & target.Interface, alternate ) )
	{
		FPrintf( ErrorOutput(), "Could not select the DFU alternate setting.\n" );
	}
	else if ( ( upload ? DFU_Upload( & target, path ) : DFU_Download( & target, path ) ) )
	{
		result = RETURN_OK;
	}

	while( ( message = GetMsg( target.Reg->Stack_MsgPort ) ) )
	{
		ReplyMsg( message );
	}

	USB2_Reg_Unregister( target.Reg );

	return ( result );
}

// --

int
main( void )
{
	struct RDArgs *args;
	struct MsgPort *port;
	struct IORequest *request;

	LONG options[ARG_COUNT];
	const char *text;
	S32 device;
	S32 alt;
	S32 error;
	S32 result;

	port = NULL;
	request = NULL;
	device = 0;
	alt = 0;
	result = RETURN_FAIL;

	memset( options, 0, sizeof( options ) );

	args = ReadArgs( "DOWNLOAD/K,UPLOAD/K,DEVICE/K/N,ALT/K/N", options, NULL );

	if ( ! args )
	{
		PrintFault( IoErr(), "USB2DFU" );

		return ( result );
	}

	text = (const char *) ( options[ARG_UPLOAD] ? options[ARG_UPLOAD] : options[ARG_DOWNLOAD] );

	if ( options[ARG_DEVICE] )
	{
		device = *(LONG *) options[ARG_DEVICE];
	}

	if ( options[ARG_ALT] )
	{
		alt = *(LONG *) options[ARG_ALT];
	}

	if ( ( ( options[ARG_DOWNLOAD] ) && ( options[ARG_UPLOAD] ) ) ||
		( device < 0 ) || ( alt < 0 ) || ( alt > 255 ) || ( ( options[ARG_DEVICE] ) && ( ! text ) ) )
	{
		FPrintf( ErrorOutput(), "Use DOWNLOAD or UPLOAD with a nonnegative DEVICE index and ALT from 0 to 255.\n" );

		goto bailout;
	}

	port = AllocSysObjectTags( ASOT_PORT, TAG_END );

	if ( ! port )
	{
		goto bailout;
	}

	request = AllocSysObjectTags( ASOT_IOREQUEST, ASOIOR_Size, sizeof( *request ), ASOIOR_ReplyPort, port, TAG_END );

	if ( ! request )
	{
		goto bailout;
	}

	error = OpenDevice( "usb2.device", 0, request, 0 );

	if ( error )
	{
		FPrintf( ErrorOutput(), "Could not open usb2.device (%ld).\n", error );

		goto bailout;
	}

	IUSB2 = (PTR) GetInterface( (PTR) request->io_Device, "main", 1, NULL );

	if ( IUSB2 )
	{
		result = text ? RunTarget( device, alt, text, options[ARG_UPLOAD] != 0 ) : ListTargets( alt );

		DropInterface( (PTR) IUSB2 );
	}
	else
	{
		FPrintf( ErrorOutput(), "Could not open the usb2.device main interface.\n" );
	}

	CloseDevice( request );

bailout:
	FreeSysObject( ASOT_IOREQUEST, request );

	FreeSysObject( ASOT_PORT, port );

	FreeArgs( args );

	return ( result );
}

// --
