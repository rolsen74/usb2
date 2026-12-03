
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"

// --

static U32
ReadControl( struct USB2_EPResource *control, U8 type, U8 code, U16 value, U16 index, U8 *data, U16 length )
{
	struct USB2_IORequest *io;
	struct USB2_SetupData *setup;

	io = control->IORequests[0];
	setup = control->SetupData;
	setup->RequestType = REQTYPE_Read | REQTYPE_Device | type;
	setup->RequestCode = code;
	setup->Value = LE_SWAP16( value );
	setup->Index = LE_SWAP16( index );
	setup->Length = LE_SWAP16( length );
	io->io_Command = CMD_READ;
	io->io_Data = data;
	io->io_Length = length;
	io->io_SetupData = setup;
	io->io_SetupLength = sizeof( *setup );
	io->io_TimeOut = 500000;
	io->io_AllowShortPackets = TRUE;

	DoIO( (PTR) io );

	io->io_Data = NULL;
	io->io_Length = 0;

	return ( ( io->io_Error || ( io->io_Actual > length ) ) ? 0 : io->io_Actual );
}

// --

static U32
ReadString( struct USB2_EPResource *control, U8 index, U16 language, U8 *data, U16 length )
{
	U32 actual;

	actual = ReadControl( control, REQTYPE_Standard, REQCODE_Get_Descriptor,
		( DSCTYPE_String << 8 ) | index, language, data, length );

	return ( ( ( actual >= 2 ) && ( data[1] == DSCTYPE_String ) && ( data[0] == actual ) ) ? actual : 0 );
}

// --

static S32
CompatibleID( struct USB2_EPResource *control, U8 interface )
{
	static const U8 signature[] = { 'M', 0, 'S', 0, 'F', 0, 'T', 0, '1', 0, '0', 0, '0', 0 };

	static const U8 zero[7];

	U8 header[18];
	U8 *data;
	U8 *section;
	U8 vendor_code;
	U8 functions;
	U32 size;
	U32 index;
	S32 found;
	S32 seen;

	if ( ( ReadString( control, 0xee, 0, header, sizeof( header ) ) != sizeof( header ) ) ||
		( memcmp( header + 2, signature, sizeof( signature ) ) ) || ( ! header[16] ) || ( header[17] ) )
	{
		return ( FALSE );
	}

	vendor_code = header[16];

	if ( ReadControl( control, REQTYPE_Vendor, vendor_code, 0, 4, header, 16 ) != 16 )
	{
		return ( FALSE );
	}

	size = header[0] | ( (U32) header[1] << 8 );
	functions = header[8];

	if ( ( header[2] ) || ( header[3] ) || ( header[4] ) || ( header[5] != 1 ) ||
		( header[6] != 4 ) || ( header[7] ) || ( ! functions ) || ( size != 16U + 24U * functions ) ||
		( memcmp( header + 9, zero, sizeof( zero ) ) ) )
	{
		return ( FALSE );
	}

	data = AllocVecTags( size, TAG_END );

	if ( ! data )
	{
		return ( FALSE );
	}

	found = FALSE;
	seen = FALSE;

	if ( ( ReadControl( control, REQTYPE_Vendor, vendor_code, 0, 4, data, size ) == size ) &&
		( ! memcmp( data, header, 16 ) ) )
	{
		for ( index = 0; index < functions; index++ )
		{
			section = data + 16 + 24 * index;

			if ( section[0] == interface )
			{
				if ( ( seen ) || ( section[1] != 1 ) || ( memcmp( section + 18, zero, 6 ) ) )
				{
					found = FALSE;
					break;
				}

				seen = TRUE;
				found = ! memcmp( section + 2, "MTP\0\0\0\0", 8 );
			}
		}
	}

	FreeVec( data );

	return ( found );
}

// --

S32
_usb_MTP_Interface( struct USB_Struct *us )
{
	struct USB2_EPResource *control;
	struct USB2_Interface_Desc *interface;

	U8 languages[254];
	U8 string[8];
	U32 actual;
	U32 offset;
	U32 start;
	U16 language;

	control = us->us_Register->Res_Control;
	interface = us->us_StartMsg->InterfaceDescriptor;

	if ( ( ! control ) || ( ! control->SetupData ) || ( ! control->IORequests ) || ( ! control->IORequests[0] ) )
	{
		return ( FALSE );
	}

	if ( interface->InterfaceStrNr )
	{
		start = _fs_Storage_Time();

		actual = ReadString( control, 0, 0, languages, sizeof( languages ) );

		for ( offset = 2; ( offset + 1 < actual ) && ( ! ( actual & 1 ) ) &&
			( _fs_Storage_Time() - start < 2 ); offset += 2 )
		{
			language = languages[offset] | ( (U16) languages[offset + 1] << 8 );

			if ( ( language ) && ( ReadString( control, interface->InterfaceStrNr, language, string,
				sizeof( string ) ) == sizeof( string ) ) && ( ! memcmp( string + 2, "M\0T\0P", 6 ) ) )
			{
				return ( TRUE );
			}

			if ( control->IORequests[0]->io_Error == USB2Err_Device_Detached )
			{
				return ( FALSE );
			}
		}
	}

	return ( CompatibleID( control, interface->InterfaceNumber ) );
}

// --
