
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"
#include "../../../inc_Private/USB2BulkDisplay.h"
#include "../../../inc_Private/USB2TypeCBridge.h"
#include "inc/DescriptorFields.h"

// --

struct DescriptorOutput
{
	DescriptorRow Emit;
	PTR			  Target;
	U32			  Level;
};

// --

static void
Section ( struct DescriptorOutput * out, U32 level, const char * title )
{
	out->Emit ( out->Target, level, TRUE, title, "", "", "" );
	out->Level = level + 1;
}

// --

static void
Field ( struct DescriptorOutput * out, const char * label, U32 bytes, U32 value, const char * description )
{
	char size[12];
	char hex[12];

	snprintf ( size, sizeof ( size ), "%u", (unsigned)bytes );

	snprintf ( hex, sizeof ( hex ), "0x%0*X", (int)( bytes * 2 ), (unsigned)value );

	out->Emit ( out->Target, out->Level, FALSE, label, size, hex, description );
}

// --

static void
Decimal ( struct DescriptorOutput * out, const char * label, U32 bytes, U32 value, const char * description )
{
	char size[12];
	char number[12];

	snprintf ( size, sizeof ( size ), "%u", (unsigned)bytes );

	snprintf ( number, sizeof ( number ), "%u", (unsigned)value );

	out->Emit ( out->Target, out->Level, FALSE, label, size, number, description );
}

// --

static void
Note ( struct DescriptorOutput * out, const char * label, const char * description )
{
	out->Emit ( out->Target, out->Level, FALSE, label, "", "", description );
}

// --

static U32
Read_Word ( const U8 * data )
{
	return ( (U32)data[0] | ( (U32)data[1] << 8 ) );
}

// --

static const char *
Descriptor_Name ( U32 type )
{
	switch ( type )
	{
		case DSCTYPE_Device:
			return ( "Device descriptor" );
		case DSCTYPE_Configuration:
			return ( "Configuration descriptor" );
		case DSCTYPE_String:
			return ( "String descriptor" );
		case DSCTYPE_Interface:
			return ( "Interface descriptor" );
		case DSCTYPE_EndPoint:
			return ( "Endpoint descriptor" );
		case DSCTYPE_Device_Qualifier:
			return ( "Device qualifier descriptor" );
		case DSCTYPE_Other_Speed_Configuration:
			return ( "Other-speed configuration" );
		case DSCTYPE_Interface_Power:
			return ( "Interface power descriptor" );
		case DSCTYPE_OTG:
			return ( "OTG descriptor" );
		case DSCTYPE_Debug:
			return ( "Debug descriptor" );
		case DSCTYPE_Interface_Association:
			return ( "Interface association" );
		case 0x11:
			return ( "Wireless USB endpoint companion" );
		case DESC_CLASS_INTERFACE:
			return ( "Class-specific interface descriptor" );
		case DESC_CLASS_ENDPOINT:
			return ( "Class-specific endpoint descriptor" );
		case 0x29:
			return ( "Hub descriptor" );
		case 0x2a:
			return ( "SuperSpeed hub descriptor" );
		case 0x30:
			return ( "SuperSpeed endpoint companion" );
		case 0x31:
			return ( "SuperSpeedPlus isochronous companion" );
		default:
			return ( "Descriptor" );
	}
}

// --

static void
Header ( struct DescriptorOutput * out, const U8 * data, const char * name )
{
	Decimal ( out, "bLength", 1, data[0], "Descriptor length in bytes" );

	Field ( out, "bDescriptorType", 1, data[1], name );
}

// --

static void
Raw_Bytes ( struct DescriptorOutput * out, const U8 * data, U32 start, U32 length )
{
	static const char hex[] = "0123456789ABCDEF";

	U32	 offset;
	U32	 count;
	U32	 index;
	U32	 used;
	char label[24];
	char size[12];
	char description[3 * 16];

	for ( offset = start; offset < length; offset += count )
	{
		count = MIN ( length - offset, 16 );
		used  = 0;

		for ( index = 0; index < count; index++ )
		{
			if ( index )
			{
				description[used++] = ' ';
			}

			description[used++] = hex[data[offset + index] >> 4];
			description[used++] = hex[data[offset + index] & 15];
		}

		description[used] = '\0';

		snprintf ( label, sizeof ( label ), "Raw +0x%04X", (unsigned)offset );

		snprintf ( size, sizeof ( size ), "%u", (unsigned)count );

		out->Emit ( out->Target, out->Level, FALSE, label, size, "", description );
	}
}

// --

static const char *
CDC_DataProtocol( U8 protocol )
{
	switch ( protocol )
	{
		case 0x00: return ( "Defined by the communications function" );
		case 0x01: return ( "NCM network transfer block" );
		case 0x02: return ( "MBIM network transfer block" );
		case 0x30: return ( "I.430 ISDN BRI" );
		case 0x31: return ( "HDLC" );
		case 0x32: return ( "Transparent" );
		case 0x50: return ( "Q.921 management" );
		case 0x51: return ( "Q.921 data link" );
		case 0x52: return ( "Q.921 TEI multiplexor" );
		case 0x90: return ( "V.42bis data compression" );
		case 0x91: return ( "Q.931 ISDN call control" );
		case 0x92: return ( "V.120 rate adaptation" );
		case 0x93: return ( "CAPI 2.0 messages" );
		case 0xfd: return ( "Host driver identifier reserved for messages" );
		case 0xfe: return ( "Protocol Unit Functional Descriptors" );
		case 0xff: return ( "Vendor specific" );
		default: return ( "Reserved" );
	}
}

// --

static void
Class_Fields ( struct DescriptorOutput * out, const U8 * data, const char * class_label, const char * subclass_label,
			   const char * protocol_label )
{
	const char * name;

	name = data[0] ? GetClassName ( data[0], data[1], data[2] ) : "Defined by interfaces";

	Field ( out, class_label, 1, data[0], name ? name : "" );

	Field ( out, subclass_label, 1, data[1], "" );

	Field ( out, protocol_label, 1, data[2],
		( data[0] == USBCLASS_CDC_Data ) && ( ! data[1] ) ? CDC_DataProtocol( data[2] ) : "" );
}

// --

static void
BCD ( struct DescriptorOutput * out, const char * label, U32 value )
{
	char version[24];

	if ( ( ( value & 0xf ) > 9 ) || ( ( ( value >> 4 ) & 0xf ) > 9 ) || ( ( ( value >> 8 ) & 0xf ) > 9 )
		 || ( ( value >> 12 ) > 9 ) )
	{
		Field ( out, label, 2, value, "Invalid BCD" );

		return;
	}

	snprintf ( version, sizeof ( version ), "v%X.%02X", (unsigned)( value >> 8 ), (unsigned)( value & 0xff ) );

	Field ( out, label, 2, value, version );
}

// --

static void
Descriptor_Value ( struct DescriptorOutput * out, const struct DescriptorField * field, const char * label, const U8 * data )
{
	U32	 index;
	U32	 value;
	char guid[37];

	value = 0;

	for ( index = 0; index < MIN ( field->Size, 4 ); index++ )
	{
		value |= (U32)data[index] << ( index * 8 );
	}

	switch ( field->Format )
	{
		case DESC_HEX:
			Field ( out, label, field->Size, value, "" );
			break;

		case DESC_DECIMAL:
			Decimal ( out, label, field->Size, value, "" );
			break;

		case DESC_BCD:
			BCD ( out, label, value );
			break;

		case DESC_GUID:
			snprintf ( guid, sizeof ( guid ), "%08X-%04X-%04X-%02X%02X-%02X%02X%02X%02X%02X%02X", (unsigned)value,
					   (unsigned)Read_Word ( data + 4 ), (unsigned)Read_Word ( data + 6 ), (unsigned)data[8], (unsigned)data[9],
					   (unsigned)data[10], (unsigned)data[11], (unsigned)data[12], (unsigned)data[13], (unsigned)data[14],
					   (unsigned)data[15] );

			out->Emit ( out->Target, out->Level, FALSE, label, "16", "", guid );
			break;
	}
}

// --

U32
Descriptor_Fields ( struct DescriptorOutput * out, const U8 * data, U32 length, U32 offset,
					const struct DescriptorField * fields )
{
	for ( ; fields->Name; fields++ )
	{
		if ( fields->Size > length - offset )
		{
			Note ( out, fields->Name, "Truncated field" );

			break;
		}

		Descriptor_Value ( out, fields, fields->Name, data + offset );

		offset += fields->Size;
	}

	return ( offset );
}

// --

U32
Descriptor_List ( struct DescriptorOutput * out, const U8 * data, U32 length, U32 offset, const struct DescriptorField * field,
				  U32 count )
{
	U32	 index;
	char label[64];

	for ( index = 0; ( index < count ) && ( field->Size <= length - offset ); index++ )
	{
		snprintf ( label, sizeof ( label ), "%s[%u]", field->Name, (unsigned)index );

		Descriptor_Value ( out, field, label, data + offset );

		offset += field->Size;
	}

	if ( index != count )
	{
		Note ( out, field->Name, "Truncated list" );
	}

	return ( offset );
}

// --

static U32
Class_Fields_Layout ( struct DescriptorOutput * out, const struct ClassDescriptor * layout,
	const U8 * data, U32 length, S32 has_subtype )
{
	const struct DescriptorField * field;

	U32 start;
	U32 offset;
	U32 fixed_end;

	start = 2;

	if ( ( has_subtype ) && ( ( data[1] == DESC_CLASS_INTERFACE ) || ( data[1] == DESC_CLASS_ENDPOINT ) ) )
	{
		Field ( out, "bDescriptorSubtype", 1, data[2], layout->Name );

		start++;
	}

	offset = Descriptor_Fields ( out, data, length, start, layout->Fields );

	fixed_end = start;

	for ( field = layout->Fields; field->Name; field++ )
	{
		fixed_end += field->Size;
	}

	if ( ( layout->Tail ) && ( offset == fixed_end ) )
	{
		offset = layout->Tail ( out, data, length, offset );
	}

	return ( offset );
}

// --

static void
Describe_String ( struct DescriptorOutput * out, USB2_ID id, U32 tag, U8 index, const char * title, const char * value )
{
	U32	 length;
	U8	 data[255];
	char description[129];

	if ( ! index )
	{
		return;
	}

	Section ( out, 0, title );

	description[0] = '\0';

	if ( value[0] )
	{
		snprintf ( description, sizeof ( description ), "\"%.*s\"", (int)sizeof ( description ) - 3, value );
	}

	Decimal ( out, "String index", 1, index, description );

	length = USB2_Attr_Get ( id, tag, data, sizeof ( data ) );

	if ( ( length < 2 ) || ( length > sizeof ( data ) ) )
	{
		Note ( out, "Raw descriptor", "Unavailable" );

		return;
	}

	Header ( out, data, "String descriptor" );

	Raw_Bytes ( out, data, 0, length );
}

// --

static void
Describe_Hub ( struct DescriptorOutput * out, const struct USB2_FktNode * node )
{
	U8	data[sizeof ( struct USB2_HUB_Desc )];
	U32 length;

	length = USB2_Attr_Get ( node->ID, USB2Tag_Attr_HUBDesc, data, sizeof ( data ) );

	if ( ( length < 2 ) || ( length > sizeof ( data ) ) )
	{
		return;
	}

	length = MIN ( length, data[0] );

	if ( length < 2 )
	{
		return;
	}

	Section ( out, 0, Descriptor_Name ( data[1] ) );

	Header ( out, data, Descriptor_Name ( data[1] ) );

	if ( length >= 7 )
	{
		Decimal ( out, "bNbrPorts", 1, data[2], "Downstream ports" );

		Field ( out, "wHubCharacteristics", 2, Read_Word ( data + 3 ), "" );

		Decimal ( out, "bPwrOn2PwrGood", 1, data[5], "Power-on delay in 2 ms units" );

		Decimal ( out, "bHubContrCurrent", 1, data[6], "Hub controller current field" );
	}

	if ( ( data[1] == 0x2a ) && ( length >= 10 ) )
	{
		Decimal ( out, "bHubHdrDecLat", 1, data[7], "Header decode latency" );

		Field ( out, "wHubDelay", 2, Read_Word ( data + 8 ), "" );
	}

	Raw_Bytes ( out, data, 0, length );
}

// --

static void
Describe_Device ( struct DescriptorOutput * out, const struct USB2_FktNode * node )
{
	static const char * const speeds[] = {
		[USBSPEED_Low]	 = "Low speed (1.5 Mb/s)",
		[USBSPEED_Full]	 = "Full speed (12 Mb/s)",
		[USBSPEED_High]	 = "High speed (480 Mb/s)",
		[USBSPEED_Super] = "SuperSpeed",
	};

	const U8 * data;

	char id[24];

	data = (const U8 *)&node->DevDsc;

	Section ( out, 0, "Device descriptor" );

	Header ( out, data, "Device descriptor" );

	BCD ( out, "bcdUSB", Read_Word ( data + 2 ) );

	Class_Fields ( out, data + 4, "bDeviceClass", "bDeviceSubClass", "bDeviceProtocol" );

	Decimal ( out, "bMaxPacketSize0", 1, data[7], "Endpoint 0 packet size field" );

	Field ( out, "idVendor", 2, Read_Word ( data + 8 ), node->ManufacturerStr );

	Field ( out, "idProduct", 2, Read_Word ( data + 10 ), node->ProductStr );

	BCD ( out, "bcdDevice", Read_Word ( data + 12 ) );

	Decimal ( out, "iManufacturer", 1, data[14], node->ManufacturerStr );

	Decimal ( out, "iProduct", 1, data[15], node->ProductStr );

	Decimal ( out, "iSerialNumber", 1, data[16], node->SerialStr );

	Decimal ( out, "bNumConfigurations", 1, data[17], "" );

	if ( ( node->Speed < sizeof ( speeds ) / sizeof ( speeds[0] ) ) && ( speeds[node->Speed] ) )
	{
		Note ( out, "Connection speed", speeds[node->Speed] );
	}

	snprintf ( id, sizeof ( id ), "0x%08lX%08lX", (unsigned long)( node->ID >> 32 ), (unsigned long)( node->ID & 0xffffffffU ) );

	Note ( out, "Stack function ID", id );

	if ( ( data[0] != sizeof ( node->DevDsc ) ) || ( data[1] != DSCTYPE_Device ) )
	{
		Raw_Bytes ( out, data, 0, sizeof ( node->DevDsc ) );
	}

	if ( data[4] == USBCLASS_HUB )
	{
		Describe_Hub ( out, node );
	}

	Describe_String ( out, node->ID, USB2Tag_Attr_ManufacturerStr, data[14], "Manufacturer string", node->ManufacturerStr );

	Describe_String ( out, node->ID, USB2Tag_Attr_ProductStr, data[15], "Product string", node->ProductStr );

	Describe_String ( out, node->ID, USB2Tag_Attr_SerialStr, data[16], "Serial number string", node->SerialStr );
}

// --

static void
Config_Fields ( struct DescriptorOutput * out, const U8 * data, U32 speed )
{
	char attributes[64];
	char power[24];

	snprintf ( attributes, sizeof ( attributes ), "%s%s", ( data[7] & 0x40 ) ? "Self-powered" : "Bus-powered",
			   ( data[7] & 0x20 ) ? ", remote wakeup" : "" );

	power[0] = '\0';

	if ( speed <= USBSPEED_Super )
	{
		snprintf ( power, sizeof ( power ), "%u mA", (unsigned)data[8] * ( speed == USBSPEED_Super ? 8U : 2U ) );
	}

	Decimal ( out, "wTotalLength", 2, Read_Word ( data + 2 ), "Configuration length in bytes" );

	Decimal ( out, "bNumInterfaces", 1, data[4], "" );

	Decimal ( out, "bConfigurationValue", 1, data[5], "" );

	Decimal ( out, "iConfiguration", 1, data[6], "Configuration string index" );

	Field ( out, "bmAttributes", 1, data[7], attributes );

	Field ( out, "bMaxPower", 1, data[8], power );
}

// --

static void
Interface_Fields ( struct DescriptorOutput * out, const U8 * data )
{
	Decimal ( out, "bInterfaceNumber", 1, data[2], "" );

	Decimal ( out, "bAlternateSetting", 1, data[3], "" );

	Decimal ( out, "bNumEndpoints", 1, data[4], "" );

	Class_Fields ( out, data + 5, "bInterfaceClass", "bInterfaceSubClass", "bInterfaceProtocol" );

	Decimal ( out, "iInterface", 1, data[8], "Interface string index" );
}

// --

static void
Endpoint_Fields ( struct DescriptorOutput * out, const U8 * data )
{
	static const char * const types[] = { "Control", "Isochronous", "Bulk", "Interrupt" };

	U32	 packet;
	char description[32];

	packet = Read_Word ( data + 4 );

	Field ( out, "bEndpointAddress", 1, data[2], ( data[2] & EPADR_Dir_In ) ? "IN" : "OUT" );

	Field ( out, "bmAttributes", 1, data[3], types[data[3] & EPATT_Type_Mask] );

	snprintf ( description, sizeof ( description ), "%u bytes per packet", (unsigned)( packet & 0x07ff ) );

	Field ( out, "wMaxPacketSize", 2, packet, description );

	Decimal ( out, "bInterval", 1, data[6], "Polling interval field" );
}

// --

static void
Association_Fields ( struct DescriptorOutput * out, const U8 * data )
{
	Decimal ( out, "bFirstInterface", 1, data[2], "" );

	Decimal ( out, "bInterfaceCount", 1, data[3], "" );

	Class_Fields ( out, data + 4, "bFunctionClass", "bFunctionSubClass", "bFunctionProtocol" );

	Decimal ( out, "iFunction", 1, data[7], "Function string index" );
}

// --

static U32
HID_Fields ( struct DescriptorOutput * out, const U8 * data, U32 length )
{
	U32 offset;
	U32 index;

	BCD ( out, "bcdHID", Read_Word ( data + 2 ) );

	Decimal ( out, "bCountryCode", 1, data[4], "" );

	Decimal ( out, "bNumDescriptors", 1, data[5], "Number of subordinate descriptors" );

	for ( index = 0, offset = 6; ( index < data[5] ) && ( length - offset >= 3 ); index++, offset += 3 )
	{
		Field ( out, "bDescriptorType", 1, data[offset], data[offset] == 0x22 ? "Report descriptor" : "" );

		Decimal ( out, "wDescriptorLength", 2, Read_Word ( data + offset + 1 ), "Subordinate descriptor length in bytes" );
	}

	if ( index != data[5] )
	{
		Note ( out, "Descriptor entries", "Truncated" );
	}

	return ( offset );
}

// --

static U32
Bulk_Display_Map( struct DescriptorOutput *out, const U8 *data, U32 length, U32 offset,
	const U8 *interface, U32 available )
{
	const U8 *ep;
	const char *problem;
	U32 endpoint_size;
	U32 endpoint_count;
	U32 bulk_out;
	U32 out_addresses;
	U32 in_addresses;
	U32 notifications;
	U32 mapped_endpoints;
	U32 primary_sinks;
	U32 secondary_count;
	U32 expected;
	U32 index;
	U32 map;
	U32 number;
	U32 sink;
	U32 bit;
	U32 cursor;
	S32 complete;
	char description[80];

	bulk_out = 0;
	out_addresses = 0;
	in_addresses = 0;
	notifications = 0;
	endpoint_count = 0;
	mapped_endpoints = 0;
	primary_sinks = 0;
	secondary_count = 0;
	complete = interface[0] <= available;

	if ( offset != 8 )
	{
		return ( offset );
	}

	for ( cursor = interface[0]; cursor < available; cursor += endpoint_size )
	{
		ep = interface + cursor;
		endpoint_size = ep[0];

		if ( ( endpoint_size < 2 ) || ( endpoint_size > available - cursor ) )
		{
			complete = FALSE;
			break;
		}

		if ( ( ep[1] == DSCTYPE_Interface ) || ( ep[1] == DSCTYPE_Interface_Association ) ||
			( ep[1] == DSCTYPE_Configuration ) || ( ep[1] == DSCTYPE_Other_Speed_Configuration ) )
		{
			break;
		}

		if ( ep[1] != DSCTYPE_EndPoint )
		{
			continue;
		}

		endpoint_count++;

		if ( endpoint_size < 7 )
		{
			complete = FALSE;
			continue;
		}

		number = ep[2] & 15;
		bit = 1U << number;

		if ( ( ! number ) || ( ep[2] & 0x70 ) )
		{
			Note ( out, "BDP endpoint", "Invalid endpoint address" );

			continue;
		}

		if ( ep[2] & EPADR_Dir_In )
		{
			if ( in_addresses & bit )
			{
				Note ( out, "BDP endpoint", "Duplicate IN endpoint address" );
			}

			in_addresses |= bit;

			if ( ( ep[3] & EPATT_Type_Mask ) == EPATT_Type_Interrupt )
			{
				notifications++;

				snprintf ( description, sizeof ( description ), "Endpoint 0x%02X, interrupt IN", (unsigned) ep[2] );

				Note ( out, "Shared notification channel", description );
			}
		}
		else
		{
			if ( out_addresses & bit )
			{
				Note ( out, "BDP endpoint", "Duplicate OUT endpoint address" );
			}

			out_addresses |= bit;

			if ( ( ep[3] & EPATT_Type_Mask ) == EPATT_Type_Bulk )
			{
				bulk_out |= bit;
			}
		}
	}

	if ( endpoint_count < interface[4] )
	{
		complete = FALSE;
	}

	expected = (U32) data[4] + 1;

	if ( expected == 1 )
	{
		Note ( out, "bNumStreamSinks", "Expected at least one primary stream sink" );
	}
	else if ( expected > 15 )
	{
		Note ( out, "bNumStreamSinks", "Too many sinks for the available bulk OUT endpoint numbers" );
	}

	for ( index = 0; ( index < expected ) && ( length - offset >= 2 ); index++, offset += 2 )
	{
		map = Read_Word ( data + offset );
		number = map & 15;
		sink = ( map >> 5 ) & 15;
		bit = 1U << number;

		if ( map & 0x10 )
		{
			secondary_count++;

			snprintf ( description, sizeof ( description ), "Shared secondary data, endpoint 0x%02X OUT", (unsigned) number );
		}
		else
		{
			snprintf ( description, sizeof ( description ), "Primary data, sink %u, endpoint 0x%02X OUT",
				(unsigned) sink, (unsigned) number );
		}

		Field ( out, "wStreamSinkMap", 2, map, description );

		if ( map & 0xfe00 )
		{
			Note ( out, "wStreamSinkMap", "Reserved bits set" );
		}

		if ( map & 0x10 )
		{
			if ( sink )
			{
				Note ( out, "wStreamSinkMap", "Secondary channel must have a zero sink index" );
			}
		}
		else
		{
			if ( primary_sinks & ( 1U << sink ) )
			{
				Note ( out, "wStreamSinkMap", "Duplicate primary sink index" );
			}

			primary_sinks |= 1U << sink;
		}

		problem = NULL;

		if ( ! number )
		{
			problem = "Endpoint zero is reserved for control";
		}
		else if ( mapped_endpoints & bit )
		{
			problem = "Duplicate endpoint mapping";
		}
		else if ( ( ! ( bulk_out & bit ) ) && ( out_addresses & bit ) )
		{
			problem = "Mapped OUT endpoint is not bulk";
		}
		else if ( ( ! ( bulk_out & bit ) ) && ( complete ) )
		{
			problem = "Mapped bulk OUT endpoint is absent from this alternate setting";
		}

		if ( problem )
		{
			Note ( out, "wStreamSinkMap", problem );
		}

		mapped_endpoints |= bit;
	}

	if ( index != expected )
	{
		Note ( out, "wStreamSinkMap", "Truncated map" );
	}
	else
	{
		if ( length != offset )
		{
			Note ( out, "wStreamSinkMap", "Unexpected bytes after the declared map" );
		}

		if ( secondary_count != 1 )
		{
			Note ( out, "wStreamSinkMap", "Expected one shared secondary channel" );
		}

		if ( bulk_out & ~mapped_endpoints )
		{
			Note ( out, "wStreamSinkMap", "This alternate setting has unmapped bulk OUT endpoints" );
		}
	}

	if ( endpoint_count > interface[4] )
	{
		Note ( out, "BDP endpoints", "More endpoint descriptors than bNumEndpoints" );
	}

	if ( ! complete )
	{
		Note ( out, "BDP endpoints", "Descriptor list is incomplete" );
	}
	else if ( notifications != 1 )
	{
		Note ( out, "BDP endpoints", "Expected one shared interrupt IN endpoint" );
	}

	return ( offset );
}

// --

static const U8 *
CDC_DataOwner( const U8 *data, U32 size, U8 number )
{
	const U8 *desc;
	const U8 *control;
	const U8 *owner;
	const U8 *iad;
	const U8 *iad_control;
	const U8 *first_union;

	U32 offset;
	U32 length;
	U32 index;
	U32 end;
	S32 union_conflict;
	S32 iad_union;

	control = NULL;
	owner = NULL;
	iad = NULL;
	iad_control = NULL;
	iad_union = FALSE;
	first_union = NULL;
	union_conflict = FALSE;

	for ( offset = 0; offset + 2 <= size; offset += length )
	{
		desc = data + offset;
		length = desc[0];

		if ( ( length < 2 ) || ( length > size - offset ) )
		{
			return ( NULL );
		}

		if ( desc[1] == DSCTYPE_Interface_Association )
		{
			control = NULL;

			if ( ( length >= 8 ) && ( number >= desc[2] ) && ( number < (U32) desc[2] + desc[3] ) )
			{
				if ( ( desc[4] != USBCLASS_CDC_Control ) ||
					( ( iad ) && ( memcmp( iad + 2, desc + 2, 5 ) ) ) )
				{
					return ( NULL );
				}

				iad = desc;
			}
		}
		else if ( desc[1] == DSCTYPE_Interface )
		{
			first_union = NULL;
			union_conflict = FALSE;
			control = ( length >= 9 ) && ( ! desc[3] ) && ( desc[5] == USBCLASS_CDC_Control ) ? desc : NULL;

			if ( ( control ) && ( iad ) && ( iad[2] == control[2] ) &&
				( iad[5] == control[6] ) && ( iad[6] == control[7] ) )
			{
				iad_control = control;
			}
		}
		else if ( ( control ) && ( desc[1] == DESC_CLASS_INTERFACE ) && ( length >= 5 ) &&
			( desc[2] == 6 ) && ( desc[3] == control[2] ) )
		{
			iad_union |= ( control == iad_control );

			if ( first_union )
			{
				union_conflict |= ( length != first_union[0] ) || ( memcmp( first_union, desc, length ) );

				if ( ( union_conflict ) && ( ( owner == control ) || ( iad_control == control ) ) )
				{
					return ( NULL );
				}
			}
			else
			{
				first_union = desc;
			}

			for ( index = 4; index < length; index++ )
			{
				if ( desc[index] == number )
				{
					if ( ( union_conflict ) || ( ( owner ) && ( owner != control ) ) )
					{
						return ( NULL );
					}

					owner = control;
				}
			}
		}
	}

	if ( ( offset != size ) || ( ( iad ) && ( ( ! iad_control ) || ( ( owner ) && ( owner != iad_control ) ) ) ) )
	{
		return ( NULL );
	}

	if ( ! owner )
	{
		return ( iad_union ? NULL : iad_control );
	}

	for ( offset = 0; offset < size; offset += desc[0] )
	{
		desc = data + offset;

		if ( ( desc[1] == DSCTYPE_Interface_Association ) && ( desc[0] >= 8 ) )
		{
			end = (U32) desc[2] + desc[3];

			if ( ( owner[2] >= desc[2] ) && ( owner[2] < end ) &&
				( ( number < desc[2] ) || ( number >= end ) ) )
			{
				return ( NULL );
			}
		}
	}

	return ( owner );
}

// --

static void
Describe_Stream ( struct DescriptorOutput * out, const U8 * data, U32 size, U32 speed, S32 interface_only, S32 phdc_device )
{
	const struct ClassDescriptor * layout;

	const U8 *	 descriptor;
	const U8 *	 interface;
	const U8 *	 owner;
	const char * name;

	U32	 offset;
	U32	 length;
	U32	 type;
	U32	 level;
	U32	 child_level;
	U32	 first_interface;
	U32	 last_interface;
	U32	 total;
	U32	 scope_end;
	U32	 config_start;
	U32	 decoded;
	U32	 previous;
	U8	 phdc_format;
	S32	 endpoint;
	S32	 endpoint_seen;
	S32	 hid;
	S32	 phdc;
	char title[96];
	char description[64];

	offset			= 0;
	scope_end		= size;
	config_start = size;
	child_level		= 1;
	first_interface = 0;
	last_interface	= 0;
	interface		= NULL;
	endpoint		= FALSE;
	endpoint_seen	= FALSE;
	phdc = FALSE;
	phdc_format = 0;
	previous = 0;

	while ( offset < size )
	{
		descriptor = data + offset;
		length	   = descriptor[0];

		if ( ( length < 2 ) || ( length > size - offset ) )
		{
			snprintf ( title, sizeof ( title ), "Malformed descriptor at +0x%04X", (unsigned)offset );

			Section ( out, child_level, title );

			Raw_Bytes ( out, descriptor, 0, size - offset );

			return;
		}

		type = descriptor[1];

		if ( ( interface_only ) && ( offset )
			 && ( ( type == DSCTYPE_Interface ) || ( type == DSCTYPE_Interface_Association ) || ( type == DSCTYPE_Configuration )
				  || ( type == DSCTYPE_Other_Speed_Configuration ) ) )
		{
			return;
		}

		hid = ( type == 0x21 ) && ( interface ) && ( interface[5] == USBCLASS_HID );

		if ( ( phdc_device ) && ( interface ) && ( previous == DSCTYPE_Interface ) &&
			( ( ! interface[5] ) || ( interface[5] == USBCLASS_Vendor_Specific ) ) &&
			( ! interface[6] ) && ( ! interface[7] ) && ( type == 0x20 ) && ( length == 4 ) )
		{
			phdc = TRUE;
		}

		if ( ( phdc ) && ( previous == DSCTYPE_Interface ) && ( type == 0x20 ) && ( length == 4 ) )
		{
			phdc_format = descriptor[2];
		}

		layout = phdc ? PHDC_Descriptor ( descriptor, length,
			( phdc_format == 2 ) && ( ! endpoint_seen ) && ( previous == 0x20 ) ) :
			Class_Descriptor ( interface, descriptor, length );

		name  = hid ? "HID descriptor" : Descriptor_Name ( type );

		if ( ( layout ) && ( ( phdc ) || ( ( interface ) && ( interface[5] == USBCLASS_AV_Device ) ) ) )
		{
			name = layout->Name;
		}
		else if ( ( phdc ) && ( type == 0x30 ) && ( ( speed < USBSPEED_Super ) || ( ! endpoint_seen ) ) )
		{
			name = "Descriptor";
		}

		level = child_level;

		snprintf ( title, sizeof ( title ), "%s [0x%02X]", layout ? layout->Name : name, (unsigned)type );

		switch ( type )
		{
			case DSCTYPE_Configuration:
			case DSCTYPE_Other_Speed_Configuration:
				level		   = 0;
				child_level	   = 1;
				last_interface = 0;
				interface	   = NULL;
				endpoint	   = FALSE;
				endpoint_seen  = FALSE;
				phdc = FALSE;
				phdc_format = 0;

				if ( length >= 9 )
				{
					snprintf ( title, sizeof ( title ), "%s %u", name, (unsigned)descriptor[5] );
				}
				break;

			case DSCTYPE_Interface_Association:
				level		   = 1;
				child_level	   = 2;
				last_interface = 0;
				interface	   = NULL;
				endpoint	   = FALSE;
				endpoint_seen  = FALSE;
				phdc = FALSE;
				phdc_format = 0;

				if ( length >= 8 )
				{
					first_interface = descriptor[2];
					last_interface	= first_interface + descriptor[3];
				}
				break;

			case DSCTYPE_Interface:
				interface = ( length >= 9 ) ? descriptor : NULL;
				endpoint  = FALSE;
				endpoint_seen = FALSE;
				phdc_format = 0;
				phdc = ( interface ) && ( interface[5] == USBCLASS_Personal_Healthcase ) &&
					( ! interface[6] ) && ( ! interface[7] );
				level	  = interface_only ? 0 : 1;

				if ( length >= 9 )
				{
					if ( ( descriptor[2] >= first_interface ) && ( descriptor[2] < last_interface ) )
					{
						level++;
					}

					snprintf ( title, sizeof ( title ), "Interface %u, alternate %u", (unsigned)descriptor[2],
							   (unsigned)descriptor[3] );
				}

				child_level = level + 1;
				break;

			case DSCTYPE_EndPoint:
				endpoint = ( length >= 7 );
				endpoint_seen = TRUE;

				if ( length >= 7 )
				{
					snprintf ( title, sizeof ( title ), "Endpoint 0x%02X %s", (unsigned)descriptor[2],
							   ( descriptor[2] & EPADR_Dir_In ) ? "IN" : "OUT" );
				}
				break;

			case 0x21:
			case 0x22:
				if ( ( phdc ) && ( endpoint ) &&
					( ( ( type == 0x21 ) && ( previous == DSCTYPE_EndPoint ) ) ||
					  ( ( type == 0x22 ) && ( previous == 0x21 ) ) ) )
				{
					level++;
				}
				else if ( phdc )
				{
					endpoint = FALSE;
				}
				break;

			case 0x11:
				if ( ( endpoint ) && ( previous == DSCTYPE_EndPoint ) )
				{
					level++;
				}
				break;

			case DESC_CLASS_ENDPOINT:
			case 0x30:
			case 0x31:
				if ( ( endpoint ) && ( ! ( phdc && layout ) ) )
				{
					level++;
				}
				break;

			case DESC_CLASS_INTERFACE:
				endpoint = FALSE;
				break;
		}

		Section ( out, level, title );

		Header ( out, descriptor, name );

		decoded = 0;

		if ( ( ( type == DSCTYPE_Configuration ) || ( type == DSCTYPE_Other_Speed_Configuration ) ) && ( length >= 9 ) )
		{
			Config_Fields ( out, descriptor, speed );

			decoded = 9;

			total = Read_Word ( descriptor + 2 );
			scope_end = ( total <= size - offset ) ? offset + total : size;
			config_start = offset + length;
			first_interface = 0;
			last_interface = 0;

			if ( total > size - offset )
			{
				snprintf ( description, sizeof ( description ), "%u of %u bytes cached", (unsigned)( size - offset ),
						   (unsigned)total );

				Note ( out, "Configuration stream", description );
			}
		}
		else if ( ( type == DSCTYPE_Interface ) && ( length >= 9 ) )
		{
			Interface_Fields ( out, descriptor );

			if ( ( descriptor[5] == USBCLASS_CDC_Data ) && ( ! descriptor[6] ) && ( ! descriptor[7] ) &&
				( config_start < scope_end ) )
			{
				owner = CDC_DataOwner( data + config_start, scope_end - config_start, descriptor[2] );

				if ( owner )
				{
					name = GetClassName( owner[5], owner[6], owner[7] );

					snprintf( description, sizeof( description ), "Interface %u, %s", (unsigned) owner[2], name );

					Note( out, "CDC control function", description );
				}
			}

			if ( USB2_BridgeInterface( descriptor, length ) )
			{
				const char *problem;
				U8 address;

				if ( ( descriptor[2] >= first_interface ) && ( descriptor[2] < last_interface ) )
				{
					Note ( out, "USB Type-C Bridge", "Bridge interface belongs to another function" );
				}

				problem = USB2_BridgeValidate( descriptor, offset < scope_end ? scope_end - offset : 0, speed, &address );

				if ( problem )
				{
					Note ( out, "USB Type-C Bridge", problem );
				}
			}

			if ( USB2_BDPInterface( descriptor, length ) )
			{
				if ( speed < USBSPEED_High )
				{
					Note ( out, "BDP interface", "Bulk Display requires High Speed or higher" );
				}

				if ( ( offset + length > scope_end ) || ( scope_end - offset - length < 2 ) ||
					( descriptor[length] < 8 ) || ( descriptor[length] > scope_end - offset - length ) ||
					( descriptor[length + 1] != USB2_BDP_DESC ) )
				{
					Note ( out, "BDP interface", "Missing adjacent Bulk Display class descriptor" );
				}
			}

			decoded = 9;
		}
		else if ( ( type == DSCTYPE_EndPoint ) && ( length >= 7 ) )
		{
			Endpoint_Fields ( out, descriptor );

			if ( ( interface ) && ( USB2_BDPInterface( interface, interface[0] ) ) &&
				( ! USB2_BDPEndpoint( descriptor, offset < scope_end ? scope_end - offset : 0, speed ) ) )
			{
				Note ( out, "BDP endpoint", "Invalid packet size, interval, attributes or SuperSpeed bulk companion" );
			}

			decoded = 7;

			if ( ( length >= 9 ) && ( interface ) && ( interface[5] == USBCLASS_Audio )
				 && ( ( interface[6] == 2 ) || ( interface[6] == 3 ) ) && ( interface[7] == 0 ) )
			{
				decoded = Descriptor_Fields ( out, descriptor, length, decoded,
											  DESC_FIELDS ( DESC_BYTE ( bRefresh ), DESC_BITS ( bSynchAddress, 1 ) ) );
			}
		}
		else if ( ( type == DSCTYPE_Interface_Association ) && ( length >= 8 ) )
		{
			Association_Fields ( out, descriptor );

			decoded = 8;
		}
		else if ( ( hid ) && ( length >= 6 ) )
		{
			decoded = HID_Fields ( out, descriptor, length );
		}
		else if ( layout )
		{
			if ( ( endpoint_seen ) && ( interface ) && ( interface[5] == USBCLASS_Content_Security ) )
			{
				Note ( out, "Descriptor placement", "Content Security interface descriptors must precede endpoints" );
			}

			decoded = Class_Fields_Layout ( out, layout, descriptor, length,
				( ! interface ) || ( interface[5] != USBCLASS_AV_Device ) );

			if ( ( type == 0x21 ) && ( interface ) && ( interface[5] == USBCLASS_Bulk_Display ) )
			{
				if ( ( length < 4 ) || ( ! USB2_BDPVersion( descriptor ) ) )
				{
					Note ( out, "BDP version", "Invalid BCD version" );
				}

				if ( descriptor != interface + interface[0] )
				{
					Note ( out, "BDP descriptor", "Duplicate or misplaced class descriptor" );
				}

				total = interface - data;

				decoded = Bulk_Display_Map ( out, descriptor, length, decoded, interface,
					( total < scope_end ) ? scope_end - total : 0 );
			}
		}
		else if ( type == 0x11 )
		{
			if ( ( endpoint ) && ( previous == DSCTYPE_EndPoint ) && ( length == 10 ) )
			{
				decoded = Descriptor_Fields ( out, descriptor, length, 2,
					DESC_FIELDS ( DESC_BYTE ( bMaxBurst ), DESC_BYTE ( bMaxSequence ),
						DESC_WORD ( wMaxStreamDelay ), DESC_WORD ( wOverTheAirPacketSize ),
						DESC_BYTE ( bOverTheAirInterval ), DESC_BITS ( bmCompAttributes, 1 ) ) );
			}
			else
			{
				Note ( out, "Wireless endpoint companion", "Invalid length or misplaced descriptor" );
			}
		}
		else if ( ( type == 0x30 ) && ( ( ! phdc ) || ( ( speed >= USBSPEED_Super ) && ( endpoint_seen ) ) ) )
		{
			decoded = Descriptor_Fields (
				out, descriptor, length, 2,
				DESC_FIELDS ( DESC_BYTE ( bMaxBurst ), DESC_BITS ( bmAttributes, 1 ), DESC_WORD ( wBytesPerInterval ) ) );
		}
		else if ( type == 0x31 )
		{
			decoded = Descriptor_Fields ( out, descriptor, length, 2,
										  DESC_FIELDS ( DESC_BITS ( wReserved, 2 ), DESC_LONG ( dwBytesPerInterval ) ) );
		}

		Raw_Bytes ( out, descriptor, decoded, length );

		previous = type;
		offset += length;
	}
}

// --

static const char *
Billboard_String( const U8 *strings, U32 size, U8 index, char *text )
{
	U32 length;
	U32 offset;
	U32 used;
	U32 code;

	if ( ! index )
	{
		return ( "No string" );
	}

	while ( size >= 3 )
	{
		length = strings[1];

		if ( ( length < 2 ) || ( length & 1 ) || ( length >= size ) || ( strings[2] != DSCTYPE_String ) )
		{
			break;
		}

		if ( strings[0] == index )
		{
			used = 0;

			for ( offset = 3; offset <= length; offset += 2 )
			{
				code = Read_Word( strings + offset );

				text[used++] = ( ( code >= 32 && code < 127 ) || ( code >= 160 && code <= 255 ) ) ? code : '?';
			}

			text[used] = 0;

			return ( text );
		}

		strings += length + 1;
		size -= length + 1;
	}

	return ( "String unavailable" );
}

// --

static U32
Billboard_Status( const U8 *desc, U32 mode )
{
	return ( ( desc[8 + mode / 4] >> ( ( mode % 4 ) * 2 ) ) & 3 );
}

// --

static void
Describe_Billboard( struct DescriptorOutput *out, const U8 *desc, U32 length,
	const U8 *strings, U32 string_size )
{
	static const char *const status[] = { "Unspecified error", "Not attempted or exited", "Attempted unsuccessfully", "Configured successfully" };
	static const char *const power[] = { "1 W", "1.5 W", "2 W", "3 W", "4 W", "5 W", "6 W", "Reserved" };

	const U8 *entry;
	const char *detail;
	U32 version;
	U32 count;
	U32 preferred;
	U32 vconn;
	U32 svid;
	U32 index;
	char title[40];
	char text[128];

	Section( out, 1, "Billboard capability" );

	Header( out, desc, "Device capability" );

	if ( ( length < USB2_BILLBOARD_HEADER_SIZE ) || ( desc[4] > ( length - USB2_BILLBOARD_HEADER_SIZE ) / 4 ) )
	{
		Note( out, "Billboard capability", "Invalid mode table length" );

		return;
	}

	count = desc[4];
	preferred = desc[5];
	vconn = Read_Word( desc + 6 );
	version = Read_Word( desc + 40 );

	Field( out, "bcdVersion", 2, version, version ? "Billboard specification revision" : "Billboard specification 1.0" );

	Decimal( out, "iAdditionalInfoURL", 1, desc[3], Billboard_String( strings, string_size, desc[3], text ) );

	Decimal( out, "Mode count", 1, count, "Alternate and USB4 modes" );

	if ( preferred == 255 )
	{
		Field( out, "Preferred mode index", 1, preferred, "No preference" );
	}
	else
	{
		Decimal( out, "Preferred mode index", 1, preferred, preferred < count ? "" : "Outside mode table" );
	}

	Field( out, "VCONN power", 2, vconn, ( vconn & 0x8000 ) ? "Not required" : power[vconn & 7] );

	if ( ( version >= 0x0110 ) && ( preferred < count ) && ( Billboard_Status( desc, preferred ) != 3 ) )
	{
		switch ( desc[42] & 3 )
		{
			case 1: detail = "Insufficient power"; break;
			case 2: detail = "No USB Power Delivery communication"; break;
			case 3: detail = "Insufficient power and no USB Power Delivery communication"; break;
			default: detail = "No additional failure information"; break;
		}

		Field( out, "bAdditionalFailureInfo", 1, desc[42], detail );
	}

	for ( index = 0; index < count; index++ )
	{
		snprintf( title, sizeof( title ), "Mode %u%s", (unsigned) index, index == preferred ? " (preferred)" : "" );

		Section( out, 2, title );

		entry = desc + USB2_BILLBOARD_HEADER_SIZE + index * 4;

		svid = Read_Word( entry );

		detail = "";

		if ( svid == 0xff01 )
		{
			detail = "DisplayPort";
		}
		else if ( ( svid == 0xff00 ) && ( version >= 0x0122 ) && ( ! index ) && ( ! entry[2] ) )
		{
			detail = "USB4";
		}

		Field( out, "SVID", 2, svid, detail );

		Decimal( out, "Mode identifier", 1, entry[2], "" );

		Note( out, "Configuration status", status[Billboard_Status( desc, index )] );

		if ( entry[3] )
		{
			Decimal( out, "Mode string", 1, entry[3], Billboard_String( strings, string_size, entry[3], text ) );
		}
	}
}

// --

static U8 *
Read_Cached_Descriptor( USB2_ID id, U32 tag, U32 *size )
{
	U8 *data;
	U32 length;

	*size = 0;

	length = USB2_Attr_Get( id, tag, NULL, 0 );

	if ( ! length )
	{
		return ( NULL );
	}

	data = AllocVecTags( length, TAG_END );

	if ( ! data )
	{
		return ( NULL );
	}

	*size = USB2_Attr_Get( id, tag, data, length );

	if ( *size != length )
	{
		FreeVec( data );

		*size = 0;

		return ( NULL );
	}

	return ( data );
}

// --

static const char *
BOSCapabilityName( U32 capability )
{
	switch ( capability )
	{
		case 2: return ( "USB 2.0 Extension" );
		case 3: return ( "SuperSpeed USB" );
		case 4: return ( "Container ID" );
		case 10: return ( "SuperSpeedPlus USB" );
		case 11: return ( "Precision Time Measurement" );
		default: return ( "" );
	}
}

// --

static void
Describe_BOS( struct DescriptorOutput *out, USB2_ID id )
{
	const U8 *desc;
	U8 *bos;
	U8 *strings;
	U32 size;
	U32 string_size;
	U32 length;
	U32 offset;
	U32 capability;
	U32 vdo;

	bos = Read_Cached_Descriptor( id, USB2Tag_Attr_BOSDesc, &size );

	if ( ! bos )
	{
		out->Level = 0;

		Note( out, "BOS capabilities", "Unavailable" );

		return;
	}

	if ( ( size < 5 ) || ( bos[0] != 5 ) || ( bos[1] != DSCTYPE_BOS ) || ( Read_Word( bos + 2 ) != size ) )
	{
		out->Level = 0;

		Note( out, "BOS capabilities", "Invalid BOS header" );

		FreeVec( bos );

		return;
	}

	strings = Read_Cached_Descriptor( id, USB2Tag_Attr_BillboardStrings, &string_size );

	Section( out, 0, "Binary Object Store" );

	Header( out, bos, "BOS descriptor" );

	Decimal( out, "wTotalLength", 2, size, "Descriptor set length" );

	Decimal( out, "bNumDeviceCaps", 1, bos[4], "Device capability count" );

	for ( offset = bos[0]; offset < size; offset += length )
	{
		desc = bos + offset;
		length = desc[0];

		if ( ( length < 3 ) || ( length > size - offset ) || ( desc[1] != DSCTYPE_Device_Capability ) )
		{
			out->Level = 1;

			Note( out, "BOS descriptor", "Invalid capability length or type" );

			break;
		}

		capability = desc[2];

		if ( capability == USB2_CAP_BILLBOARD )
		{
			Describe_Billboard( out, desc, length, strings, string_size );
		}
		else if ( ( capability == USB2_CAP_BILLBOARD_MODE ) && ( length >= 8 ) )
		{
			Section( out, 1, "Billboard mode capability" );

			Decimal( out, "Mode index", 1, desc[3], "Index in the Billboard mode table" );

			vdo = Read_Word( desc + 4 ) | ( Read_Word( desc + 6 ) << 16 );

			Field( out, "Mode VDO", 4, vdo, "Mode-specific USB Power Delivery value" );
		}
		else
		{
			Section( out, 1, "Device capability" );

			Field( out, "bDevCapabilityType", 1, capability, BOSCapabilityName( capability ) );

			Raw_Bytes( out, desc, 3, length );
		}
	}

	if ( strings )
	{
		FreeVec( strings );
	}

	FreeVec( bos );
}

// --

void
Describe_Descriptors ( const struct USB2_FktNode * node, DescriptorRow emit, PTR target )
{
	struct DescriptorOutput out;

	if ( ! node )
	{
		return;
	}

	out.Emit   = emit;
	out.Target = target;
	out.Level  = 0;

	switch ( node->Type )
	{
		case TYPE_HCD:
			Note ( &out, "Host controller", node->Name ? node->Name : "Unknown" );
			break;

		case TYPE_FUNCTION:
			Describe_Device ( &out, node );

			if ( ( node->DevDsc.DeviceClass == USBCLASS_Billboard_Device ) ||
				( ( node->CfgDesc ) && ( USB2_BDPHasInterface( (const U8 *) node->CfgDesc, node->CfgSize ) ) ) )
			{
				Describe_BOS( &out, node->ID );
			}

			if ( ( node->CfgDesc ) && ( node->CfgSize > 0 ) )
			{
				Describe_Stream ( &out, (const U8 *)node->CfgDesc, node->CfgSize, node->Speed, FALSE,
					( node->DevDsc.DeviceClass == USBCLASS_Personal_Healthcase ) &&
					( ! node->DevDsc.DeviceSubClass ) && ( ! node->DevDsc.DeviceProtocol ) );
			}
			else
			{
				out.Level = 0;

				Note ( &out, "Configuration descriptors", "Unavailable" );
			}
			break;

		case TYPE_INTERFACE:
			if ( ( node->IfcDesc ) && ( node->IfcSize > 0 ) )
			{
				Describe_Stream ( &out, (const U8 *)node->IfcDesc, node->IfcSize, node->Speed, TRUE,
					( node->DevDsc.DeviceClass == USBCLASS_Personal_Healthcase ) &&
					( ! node->DevDsc.DeviceSubClass ) && ( ! node->DevDsc.DeviceProtocol ) );
			}
			break;
	}
}

// --
