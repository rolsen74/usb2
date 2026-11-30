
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

// --

static S32
ParseDescriptors( const struct LegacyTarget *target, U8 alternate, const U8 *config, U32 size, struct PHDCInterface *interface )
{
	struct PHDCEndpoint *pipe;

	const U8 *desc;
	U32 offset;
	U32 length;
	U32 expected;
	U32 index;
	U8 qos;
	S32 selected;
	S32 found;
	S32 bulk_in;
	S32 bulk_out;

	pipe = NULL;
	expected = 0;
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
				found = TRUE;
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
				interface->StatusMask |= 1U << EPADR_Dir_Number( pipe->Address );

				if ( pipe->Type == EPATT_Type_Bulk )
				{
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
				if ( ( ! pipe ) || ( length < 4 ) )
				{
					return ( FALSE );
				}

				pipe->QoSVersion = desc[2];

				// Undefined versions do not describe version-one QoS bins.
				if ( pipe->QoSVersion == PHDC_QOS_VERSION )
				{
					qos = desc[3];

					if ( ( length != 4 ) || ( ! qos ) ||
						( ( pipe->Type == EPATT_Type_Interrupt ) && ( qos != 1 ) ) ||
						( ( pipe->Type == EPATT_Type_Bulk ) && ( qos & ~PHDC_BULK_QOS ) ) ||
						( ( ! interface->Capabilities ) && ( qos & ( qos - 1 ) ) ) )
					{
						return ( FALSE );
					}

					pipe->QoS = qos;
				}

				pipe = NULL;
				break;
			}
		}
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
