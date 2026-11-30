
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "TMC.h"

// --

static BOOL
TMC_Describe( struct TMCTarget *target )
{
	const struct USB2_Interface_Desc *interface;
	const struct USB2_EndPoint_Desc *endpoint;

	U8 *config;
	U32 remaining;
	U32 offset;
	U32 length;
	BOOL found;
	BOOL active;

	if ( ( USB2_Attr_Get( target->Interface.FKT_ID, USB2Tag_Attr_ConfigSize, & remaining, sizeof( remaining ) ) != sizeof( remaining ) ) ||
		( remaining < sizeof( struct USB2_Config_Desc ) ) || ( remaining > 65535 ) )
	{
		return ( FALSE );
	}

	config = AllocVecTags( remaining, TAG_END );

	if ( ! config )
	{
		return ( FALSE );
	}

	active = FALSE;
	offset = 0;
	target->InAddress = 0;
	target->OutAddress = 0;
	target->InterruptAddress = 0;

	if ( USB2_Attr_Get( target->Interface.FKT_ID, USB2Tag_Attr_ConfigDesc, config, remaining ) == remaining )
	{
		while( remaining >= 2 )
		{
			length = config[offset];

			if ( ( length < 2 ) || ( length > remaining ) )
			{
				break;
			}

			if ( config[offset + 1] == DSCTYPE_Interface )
			{
				if ( active )
				{
					break;
				}

				interface = (const struct USB2_Interface_Desc *) &config[offset];
				// USBTMC 1.0 Table 43 specifies alternate setting zero.
				active = ( length >= sizeof( *interface ) ) &&
					( interface->InterfaceNumber == target->Interface.IFC_Num ) && ( ! interface->AlternateSetting ) &&
					( interface->InterfaceClass == USBCLASS_Application_Specific ) &&
					( interface->InterfaceSubClass == TMC_SUBCLASS ) && ( interface->InterfaceProtocol <= TMC_USB488_PROTOCOL );

				if ( active )
				{
					target->Protocol = interface->InterfaceProtocol;
				}
			}
			else if ( ( active ) && ( length >= sizeof( *endpoint ) ) && ( config[offset + 1] == DSCTYPE_EndPoint ) )
			{
				endpoint = (const struct USB2_EndPoint_Desc *) &config[offset];

				if ( ( endpoint->Attributes & EPATT_Type_Mask ) == EPATT_Type_Bulk )
				{
					if ( endpoint->EndPointAddress & EPADR_Dir_In )
					{
						target->InAddress = endpoint->EndPointAddress;
					}
					else
					{
						target->OutAddress = endpoint->EndPointAddress;
					}
				}
				else if ( ( ( endpoint->Attributes & EPATT_Type_Mask ) == EPATT_Type_Interrupt ) &&
					( endpoint->EndPointAddress & EPADR_Dir_In ) )
				{
					target->InterruptAddress = endpoint->EndPointAddress;
				}
			}

			offset += length;
			remaining -= length;
		}
	}

	found = ( active ) && ( EPADR_Dir_Number( target->InAddress ) ) && ( EPADR_Dir_Number( target->OutAddress ) );

	FreeVec( config );

	return ( found );
}

// --

BOOL
TMC_Find( U32 index, struct TMCTarget *target )
{
	U32 candidate;

	for( candidate = 0; ; candidate++ )
	{
		if ( USB2_Ifc_FindTags( USB2Tag_Find_Class, USBCLASS_Application_Specific,
			USB2Tag_Find_SubClass, TMC_SUBCLASS, USB2Tag_Find_SeeClaimed, TRUE,
			USB2Tag_Find_Index, candidate, USB2Tag_Find_Copy, &target->Interface, TAG_END ) != &target->Interface )
		{
			return ( FALSE );
		}

		if ( TMC_Describe( target ) )
		{
			if ( ! index )
			{
				return ( TRUE );
			}

			index--;
		}
	}
}

// --
