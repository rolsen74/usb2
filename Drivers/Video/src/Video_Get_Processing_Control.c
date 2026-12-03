
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"

// --

#define UVC_CS_INTERFACE 0x24
#define UVC_VIDEO_CONTROL 1
#define UVC_VIDEO_STREAMING 2
#define UVC_HEADER 1
#define UVC_INPUT_TERMINAL 2
#define UVC_OUTPUT_TERMINAL 3
#define UVC_SELECTOR_UNIT 4
#define UVC_PROCESSING_UNIT 5
#define UVC_EXTENSION_UNIT 6
#define UVC_ENCODING_UNIT 7
#define UVC_GET_CUR 0x81
#define UVC_GET_INFO 0x86
#define UVC_BRIGHTNESS_SELECTOR 0x0200
#define UVC_CONTRAST_SELECTOR 0x0300
#define UVC_GAIN_SELECTOR 0x0400
#define UVC_SATURATION_SELECTOR 0x0700
#define UVC_SHARPNESS_SELECTOR 0x0800
#define UVC_CONTROL_TIMEOUT 500000U

// --

static S32
ListsStream( const U8 *header, U8 size, U8 stream )
{
	U32 index;

	if ( ( size < 12 ) || ( header[11] != size - 12 ) )
	{
		return ( FALSE );
	}

	for ( index = 0 ; index < header[11] ; index++ )
	{
		if ( header[12 + index] == stream )
		{
			return ( TRUE );
		}
	}

	return ( FALSE );
}

// --

static S32
SourceID( const U8 *entity, U16 version )
{
	switch( entity[2] )
	{
		case UVC_OUTPUT_TERMINAL:
			return ( entity[0] >= 9 ? entity[7] : 0 );

		case UVC_PROCESSING_UNIT:
			return ( entity[0] >= ( version >= 0x0110 ? 10 : 9 ) ? entity[4] : 0 );

		case UVC_SELECTOR_UNIT:
			return ( ( entity[0] >= 7 ) && ( entity[4] == 1 ) ? entity[5] : 0 );

		case UVC_EXTENSION_UNIT:
			return ( ( entity[0] >= 25 ) && ( entity[21] == 1 ) && ( entity[23] <= entity[0] - 25 ) ? entity[22] : 0 );

		case UVC_ENCODING_UNIT:
			return ( ( entity[0] >= 7 ) && ( 2 * entity[6] <= entity[0] - 7 ) ? entity[4] : 0 );

		default:
			return ( 0 );
	}
}

// --

static U8
ProcessingUnit( const U8 *header, U32 size, U8 terminal, U8 bit )
{
	const U8 *entities[256];
	const U8 *desc;

	U16 version;
	U32 offset;
	U32 length;
	U32 steps;
	U32 minimum;
	U8 id;
	U8 processing;

	for ( offset = 0 ; offset < 256 ; offset++ )
	{
		entities[offset] = NULL;
	}

	version = Video_LE16( &header[3] );
	minimum = version >= 0x0110 ? 10 : 9;
	processing = 0;

	for ( offset = header[0] ; offset < size ; offset += length )
	{
		desc = header + offset;
		length = desc[0];

		if ( ( length < 4 ) || ( length > size - offset ) || ( desc[1] != UVC_CS_INTERFACE ) ||
			( desc[2] < UVC_INPUT_TERMINAL ) || ( desc[2] > UVC_ENCODING_UNIT ) ||
			( ! desc[3] ) || ( entities[desc[3]] ) )
		{
			return ( 0 );
		}

		entities[desc[3]] = desc;
	}

	desc = entities[terminal];

	if ( ( ! desc ) || ( desc[2] != UVC_OUTPUT_TERMINAL ) || ( desc[0] < 9 ) ||
		( Video_LE16( &desc[4] ) != 0x0101 ) )
	{
		return ( 0 );
	}

	id = terminal;

	for ( steps = 0 ; ( id ) && ( steps < 255 ) ; steps++ )
	{
		desc = entities[id];

		if ( ! desc )
		{
			return ( 0 );
		}

		if ( desc[2] == UVC_INPUT_TERMINAL )
		{
			return ( desc[0] >= 8 ? processing : 0 );
		}

		if ( desc[2] == UVC_PROCESSING_UNIT )
		{
			// Linux UVC gadgets can retain a two-byte bitmap with bcdUVC 1.5.
			if ( ( desc[0] < minimum ) || ( desc[7] != desc[0] - minimum ) ||
				( ( version == 0x0150 ) && ( ( desc[7] < 2 ) || ( desc[7] > 3 ) ) ) )
			{
				return ( 0 );
			}

			if ( ( bit / 8 < desc[7] ) && ( desc[8 + bit / 8] & ( 1U << ( bit % 8 ) ) ) )
			{
				if ( processing )
				{
					return ( 0 );
				}

				processing = id;
			}
		}

		// A node with several sources has no unique path to the input.
		entities[id] = NULL;

		id = SourceID( desc, version );
	}

	return ( 0 );
}

// --

static U16
ProcessingIndex( struct VideoUnit *unit, U8 bit )
{
	const U8 *desc;
	const U8 *header;

	U32 remaining;
	U32 total;
	U32 length;
	U8 interface;
	U8 control;
	U8 stream;
	U8 terminal;
	U8 entity;

	desc = (PTR) unit->StartMsg->ConfigDescriptors;
	header = NULL;
	remaining = 0;
	total = 0;
	interface = 0;
	control = 0;
	stream = FALSE;
	terminal = 0;
	entity = 0;

	if ( ( ! desc ) ||
		( USB2_Attr_Get( unit->Register->FKT_ID, USB2Tag_Attr_ConfigSize, &remaining, sizeof( remaining ) ) != sizeof( remaining ) ) ||
		( remaining < 9 ) || ( desc[0] < 9 ) || ( desc[1] != DSCTYPE_Configuration ) ||
		( Video_LE16( &desc[2] ) != remaining ) )
	{
		return ( 0 );
	}

	while( remaining )
	{
		length = desc[0];

		if ( ( length < 2 ) || ( length > remaining ) )
		{
			return ( 0 );
		}

		if ( desc[1] == DSCTYPE_Interface )
		{
			if ( length < 9 )
			{
				return ( 0 );
			}

			interface = desc[2];
			control = ( ( ! desc[3] ) && ( desc[5] == USBCLASS_Video ) ) ? desc[6] : 0;
			stream = ( control == UVC_VIDEO_STREAMING ) && ( interface == unit->InterfaceNr );
		}
		else if ( desc[1] == UVC_CS_INTERFACE )
		{
			if ( ( length < 3 ) ||
				( ( header ) && ( control == UVC_VIDEO_CONTROL ) && ( interface == entity ) &&
				  ( desc >= header + total ) ) )
			{
				return ( 0 );
			}

			if ( desc[2] == UVC_HEADER )
			{
				if ( ( control == UVC_VIDEO_CONTROL ) && ( ListsStream( desc, length, unit->InterfaceNr ) ) )
				{
					total = Video_LE16( &desc[5] );

					if ( ( header ) || ( total < length ) || ( total > remaining ) )
					{
						return ( 0 );
					}

					header = desc;
					entity = interface;
				}
				else if ( stream )
				{
					if ( ( terminal ) || ( length < 13 ) || ( ! desc[3] ) || ( length != 13U + desc[3] * desc[12] ) ||
						( desc[6] != unit->VideoEndPoint ) || ( ! desc[8] ) )
					{
						return ( 0 );
					}

					terminal = desc[8];
				}
			}
		}

		desc += length;
		remaining -= length;
	}

	if ( ( ! header ) || ( ! terminal ) )
	{
		return ( 0 );
	}

	interface = ProcessingUnit( header, total, terminal, bit );

	return ( interface ? ( (U16) interface << 8 ) | entity : 0 );
}

// --

static S8
ReadProcessingControl( struct VideoUnit *unit, U8 code, U16 selector, U16 index, U8 *data, U16 length )
{
	struct USB2_IORequest *control;

	S8 error;

	control = unit->Control->IORequests[0];
	error = 0;

	if ( ! Video_Control_Index( unit, REQTYPE_Read | REQTYPE_Class | REQTYPE_Interface,
		code, selector, index, data, length, UVC_CONTROL_TIMEOUT ) )
	{
		error = control->io_Error;

		if ( ! error )
		{
			error = USB2Err_Host_RuntPacket;
		}
		else if ( error == USB2Err_Host_Stall )
		{
			error = IOERR_NOCMD;
		}
	}

	control->io_Data = NULL;

	return ( error );
}

// --

SEC_CODE S8
Video_Get_Processing_Control( struct VideoUnit *unit, struct IOStdReq *request )
{
	struct USB2_Interface *interface;

	S32 value;
	S8 error;
	U16 index;
	U16 selector;
	S32 claimed;
	U8 bit;
	U8 info;
	U8 data[2];

	if ( ( ! request->io_Data ) || ( request->io_Length < sizeof( value ) ) )
	{
		return ( IOERR_BADLENGTH );
	}

	if ( unit->USBDetached )
	{
		return ( USB2Err_Device_Detached );
	}

	if ( ( unit->Stream ) || ( unit->ReadActive ) || ( unit->StreamAltActive ) ||
		( unit->VCRequest ) || ( unit->StreamErrorResource ) )
	{
		return ( IOERR_UNITBUSY );
	}

	if ( unit->OV534 )
	{
		return ( IOERR_NOCMD );
	}

	switch ( request->io_Command )
	{
		case VIDEO_CMD_GET_CONTRAST:
			selector = UVC_CONTRAST_SELECTOR;
			bit = 1;
			break;

		case VIDEO_CMD_GET_GAIN:
			selector = UVC_GAIN_SELECTOR;
			bit = 9;
			break;

		case VIDEO_CMD_GET_SATURATION:
			selector = UVC_SATURATION_SELECTOR;
			bit = 3;
			break;

		case VIDEO_CMD_GET_SHARPNESS:
			selector = UVC_SHARPNESS_SELECTOR;
			bit = 4;
			break;

		default:
			selector = UVC_BRIGHTNESS_SELECTOR;
			bit = 0;
			break;
	}

	index = ProcessingIndex( unit, bit );

	if ( ! index )
	{
		return ( IOERR_NOCMD );
	}

	interface = USB2_Ifc_FindTags( USB2Tag_Find_FunctionID, &unit->Register->FKT_ID,
		USB2Tag_Find_Class, USBCLASS_Video, USB2Tag_Find_SubClass, UVC_VIDEO_CONTROL,
		USB2Tag_Find_InterfaceNumber, index & 0xff, TAG_END );

	if ( ! interface )
	{
		return ( IOERR_NOCMD );
	}

	claimed = ( interface != unit->StatusInterface ) && ( interface != unit->VCInterface );

	if ( ( claimed ) && ( ! USB2_Ifc_Claim( unit->Register, interface ) ) )
	{
		return ( IOERR_UNITBUSY );
	}

	error = ReadProcessingControl( unit, UVC_GET_INFO, selector, index, &info, sizeof( info ) );

	if ( ! error )
	{
		if ( request->io_Flags & VIDEO_IO_ABORT )
		{
			error = IOERR_ABORTED;
		}
		else if ( ! ( info & 1 ) )
		{
			error = IOERR_NOCMD;
		}
		else
		{
			error = ReadProcessingControl( unit, UVC_GET_CUR, selector, index, data, sizeof( data ) );
		}
	}

	if ( claimed )
	{
		USB2_Ifc_Declaim( unit->Register, interface );
	}

	if ( error )
	{
		return ( error );
	}

	value = Video_LE16( data );

	if ( ( selector == UVC_BRIGHTNESS_SELECTOR ) && ( value >= 0x8000 ) )
	{
		value -= 0x10000;
	}

	CopyMem( &value, request->io_Data, sizeof( value ) );

	request->io_Actual = sizeof( value );

	return ( 0 );
}

// --
