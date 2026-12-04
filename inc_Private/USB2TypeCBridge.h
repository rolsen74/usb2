/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef USB2_TYPE_C_BRIDGE_H
#define USB2_TYPE_C_BRIDGE_H

#define USB2_BRIDGE_CAPABILITY 0x21
#define USB2_BRIDGE_CAPABILITY_SIZE 7
#define USB2_BRIDGE_NOTIFICATION_SIZE 64

static inline S32
USB2_BridgeInterface( const U8 *data, U32 size )
{
	return ( ( size >= 9 ) && ( data[1] == DSCTYPE_Interface ) &&
		( data[5] == USBCLASS_TypeC_Bridge ) && ( ! data[6] ) && ( ! data[7] ) );
}

static inline const char *
USB2_BridgeValidate( const U8 *data, U32 size, U32 speed, U8 *endpoint )
{
	const U8 *desc;
	U32 offset;
	U32 length;

	*endpoint = 0;

	if ( ( speed != USBSPEED_Full ) && ( speed != USBSPEED_High ) )
	{
		return ( "USB Type-C Bridge requires Full or High Speed" );
	}

	if ( ( ! USB2_BridgeInterface( data, size ) ) || ( data[0] != 9 ) ||
		( data[3] ) || ( data[4] != 1 ) )
	{
		return ( "Expected alternate zero with one notification endpoint" );
	}

	if ( ( size < 9 + USB2_BRIDGE_CAPABILITY_SIZE ) || ( data[9] != USB2_BRIDGE_CAPABILITY_SIZE ) ||
		( data[10] != USB2_BRIDGE_CAPABILITY ) )
	{
		return ( "Missing adjacent Bridge capability descriptor" );
	}

	if ( ( data[11] ) || ( data[12] != 1 ) )
	{
		return ( "Unsupported Bridge descriptor version" );
	}

	for ( offset = 9 + USB2_BRIDGE_CAPABILITY_SIZE; offset < size; offset += length )
	{
		if ( size - offset < 2 )
		{
			return ( "Truncated Bridge interface descriptor" );
		}

		desc = data + offset;
		length = desc[0];

		if ( ( length < 2 ) || ( length > size - offset ) )
		{
			return ( "Malformed Bridge interface descriptors" );
		}

		if ( ( desc[1] == DSCTYPE_Interface ) && ( length >= 9 ) && ( desc[2] == data[2] ) )
		{
			return ( "Unexpected Bridge interface alternate" );
		}

		if ( ( desc[1] == DSCTYPE_Interface ) || ( desc[1] == DSCTYPE_Interface_Association ) ||
			( desc[1] == DSCTYPE_Configuration ) || ( desc[1] == DSCTYPE_Other_Speed_Configuration ) )
		{
			break;
		}

		if ( desc[1] == USB2_BRIDGE_CAPABILITY )
		{
			return ( "Duplicate Bridge capability descriptor" );
		}

		if ( desc[1] == DSCTYPE_EndPoint )
		{
			// Table 3-2 says length 9 and defines the seven Chapter 9 bytes.
			if ( ( *endpoint ) || ( ( length != 7 ) && ( length != 9 ) ) ||
				( ( desc[2] & 0xf0 ) != EPADR_Dir_In ) || ( ! ( desc[2] & 15 ) ) ||
				( desc[3] != EPATT_Type_Interrupt ) || ( desc[4] != USB2_BRIDGE_NOTIFICATION_SIZE ) ||
				( desc[5] ) || ( desc[6] != 4 ) )
			{
				return ( "Invalid Bridge notification endpoint" );
			}

			*endpoint = desc[2];
		}
	}

	return ( *endpoint ? NULL : "Missing Bridge notification endpoint" );
}

#endif
