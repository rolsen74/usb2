
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Healthcare.h"

// --

#define PHDC_CLASS_FUNCTION 0x20
#define PHDC_QOS_DESCRIPTOR 0x21
#define PHDC_METADATA_DESCRIPTOR 0x22
#define PHDC_11073_DESCRIPTOR 0x30

// --

static S32
ParseDescriptors( const struct LegacyTarget *target, U8 alternate, const U8 *config, U32 size, struct PHDCInterface *interface )
{
	struct PHDCEndpoint *pipe;
	struct PHDCEndpoint *metadata_pipe;

	const U8 *desc;
	U32 offset;
	U32 length;
	U32 expected;
	U32 index;
	U32 previous;
	U8 qos;
	S32 selected;
	S32 found;
	S32 bulk_in;
	S32 bulk_out;

	pipe = NULL;
	metadata_pipe = NULL;
	expected = 0;
	previous = 0;
	selected = FALSE;
	found = FALSE;
	bulk_in = FALSE;
	bulk_out = FALSE;

	for ( offset = 0; offset + 2 <= size; offset += length )
	{
		desc = config + offset;
		length = desc[0];

		if ( ( length < 2 ) || ( length > size - offset ) )
		{
			return ( FALSE );
		}

		if ( desc[1] == DSCTYPE_Interface )
		{
			if ( selected )
			{
				break;
			}

			selected = ( length >= 9 ) && ( desc[2] == target->Interface.IFC_Num ) && ( desc[3] == alternate ) &&
				( ! desc[6] ) && ( ! desc[7] ) &&
				( ( desc[5] == USBCLASS_Personal_Healthcase ) ||
				( ( target->Device.DeviceClass == USBCLASS_Personal_Healthcase ) &&
				( ( ! desc[5] ) || ( desc[5] == USBCLASS_Vendor_Specific ) ) ) );

			if ( selected )
			{
				expected = desc[4];
			}

			continue;
		}

		if ( ! selected )
		{
			continue;
		}

		if ( ( desc[1] == DSCTYPE_Interface_Association ) || ( desc[1] == DSCTYPE_Configuration ) ||
			( desc[1] == DSCTYPE_Other_Speed_Configuration ) )
		{
			break;
		}

		if ( ( ( ! found ) && ( desc[1] != PHDC_CLASS_FUNCTION ) ) ||
			( ( pipe ) && ( desc[1] != PHDC_QOS_DESCRIPTOR ) ) )
		{
			return ( FALSE );
		}

		if ( desc[1] != PHDC_METADATA_DESCRIPTOR )
		{
			metadata_pipe = NULL;
		}

		switch ( desc[1] )
		{
			case PHDC_CLASS_FUNCTION:
			{
				if ( ( found ) || ( length != 4 ) || ( ( desc[2] != 1 ) && ( desc[2] != 2 ) ) ||
					( desc[3] & ~PHDC_METADATA_CAPABILITY ) )
				{
					return ( FALSE );
				}

				interface->Format = desc[2];
				interface->Capabilities = desc[3];
				interface->MetadataUsable = ( desc[3] & PHDC_METADATA_CAPABILITY ) != 0;
				found = TRUE;
				break;
			}
			case PHDC_11073_DESCRIPTOR:
			{
				if ( ( interface->Format != 2 ) || ( interface->Count ) )
				{
					break;
				}

				if ( ( previous != PHDC_CLASS_FUNCTION ) || ( interface->HasSpecializations ) || ( length < 4 ) || ( desc[2] ) ||
					( length != 4U + 2U * desc[3] ) )
				{
					return ( FALSE );
				}

				interface->HasSpecializations = TRUE;
				interface->SpecializationCount = desc[3];

				for ( index = 0; index < desc[3]; index++ )
				{
					interface->Specializations[index] = desc[4 + 2 * index] | ( (U16) desc[5 + 2 * index] << 8 );
				}

				break;
			}
			case DSCTYPE_EndPoint:
			{
				if ( ( ! found ) || ( pipe ) || ( length < 7 ) || ( ! ( desc[2] & EPADR_EndPoint_Mask ) ) ||
					( desc[2] & 0x70 ) || ( ! ( ( desc[4] | ( (U32) desc[5] << 8 ) ) & 0x7ff ) ) ||
					( interface->Count == sizeof( interface->Endpoints ) / sizeof( *interface->Endpoints ) ) )
				{
					return ( FALSE );
				}

				for ( index = 0; index < interface->Count; index++ )
				{
					if ( interface->Endpoints[index].Address == desc[2] )
					{
						return ( FALSE );
					}
				}

				pipe = &interface->Endpoints[interface->Count++];
				pipe->Address = desc[2];
				pipe->Type = desc[3] & EPATT_Type_Mask;

				if ( pipe->Type == EPATT_Type_Bulk )
				{
					if ( ( ( desc[4] | ( (U32) desc[5] << 8 ) ) & 0x7ff ) <= PHDC_PREAMBLE_HEADER )
					{
						interface->MetadataUsable = FALSE;
					}

					bulk_in |= ( pipe->Address & EPADR_Dir_In ) != 0;
					bulk_out |= ( pipe->Address & EPADR_Dir_In ) == 0;
				}
				else if ( ( pipe->Type != EPATT_Type_Interrupt ) || ( ! ( pipe->Address & EPADR_Dir_In ) ) )
				{
					return ( FALSE );
				}

				break;
			}
			case PHDC_QOS_DESCRIPTOR:
			{
				if ( ( ! pipe ) || ( length < 3 ) ||
					( ( pipe->Type == EPATT_Type_Interrupt ) &&
					  ( ( length != 4 ) || ( desc[2] != PHDC_QOS_VERSION ) || ( desc[3] != 1 ) ) ) )
				{
					return ( FALSE );
				}

				pipe->QoSVersion = desc[2];

				// Undefined versions do not describe version-one QoS bins.
				if ( pipe->QoSVersion == PHDC_QOS_VERSION )
				{
					if ( length != 4 )
					{
						return ( FALSE );
					}

					qos = desc[3];

					if ( ( ! qos ) ||
						( ( pipe->Type == EPATT_Type_Bulk ) && ( qos & ~PHDC_BULK_QOS ) ) ||
						( ( ! interface->Capabilities ) && ( qos & ( qos - 1 ) ) ) )
					{
						return ( FALSE );
					}

					pipe->QoS = qos;
				}

				metadata_pipe = pipe;
				pipe = NULL;
				break;
			}
			case PHDC_METADATA_DESCRIPTOR:
			{
				if ( ! metadata_pipe )
				{
					return ( FALSE );
				}

				metadata_pipe->HasStaticMetadata = TRUE;
				metadata_pipe->StaticMetadataLength = length - 2;

				memcpy( metadata_pipe->StaticMetadata, desc + 2, length - 2 );

				metadata_pipe = NULL;
				break;
			}
		}

		previous = desc[1];
	}

	return ( ( found ) && ( ! pipe ) && ( bulk_in ) && ( bulk_out ) &&
		( interface->Count == expected ) && ( size - offset != 1 ) );
}

// --

S32
PHDC_LoadDescriptors( const struct LegacyTarget *target, U8 alternate, struct PHDCInterface *interface )
{
	U8 *config;
	U32 size;
	S32 result;

	config = Legacy_Config( &target->Interface.FKT_ID, &size );

	if ( ! config )
	{
		return ( FALSE );
	}

	memset( interface, 0, sizeof( *interface ) );

	result = ParseDescriptors( target, alternate, config, size, interface );

	free( config );

	return ( result );
}

// --

S32
PHDC_AlternateEmpty( const struct LegacyTarget *target, U8 alternate )
{
	U8 *config;
	U32 size;
	U32 offset;
	U32 length;
	S32 empty;

	config = Legacy_Config( &target->Interface.FKT_ID, &size );

	if ( ! config )
	{
		return ( FALSE );
	}

	empty = FALSE;

	for ( offset = 0; offset + 2 <= size; offset += length )
	{
		length = config[offset];

		if ( ( length < 2 ) || ( length > size - offset ) )
		{
			break;
		}

		if ( ( config[offset + 1] == DSCTYPE_Interface ) && ( length >= 9 ) &&
			( config[offset + 2] == target->Interface.IFC_Num ) && ( config[offset + 3] == alternate ) )
		{
			empty = ! config[offset + 4];
			break;
		}
	}

	free( config );

	return ( empty );
}

// --

S32
PHDC_ListAlternates( const struct LegacyTarget *target, U8 active, struct PHDCInterface *interface )
{
	U8 *config;
	U32 size;
	U32 offset;
	U32 length;
	U8 alternate;
	S32 found;
	S32 usable;

	config = Legacy_Config( &target->Interface.FKT_ID, &size );

	if ( ! config )
	{
		return ( FALSE );
	}

	found = FALSE;

	for ( offset = 0; offset + 2 <= size; offset += length )
	{
		length = config[offset];

		if ( ( length < 2 ) || ( length > size - offset ) )
		{
			break;
		}

		if ( ( config[offset + 1] == DSCTYPE_Interface ) && ( length >= 9 ) &&
			( config[offset + 2] == target->Interface.IFC_Num ) )
		{
			found = TRUE;
			alternate = config[offset + 3];

			memset( interface, 0, sizeof( *interface ) );

			usable = ParseDescriptors( target, alternate, config, size, interface );

			printf( "Alternate %u%s: %s\n", (unsigned) alternate, alternate == active ? " (active)" : "",
				! usable ? "no usable PHDC transport" :
				interface->MetadataUsable ? "raw and metadata PHDC" : "raw PHDC" );
		}
	}

	free( config );

	return ( found );
}

// --
