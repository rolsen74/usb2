
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Legacy.h"

// --

static enum LegacyDVBMember
MemberRole( const struct USB2_Interface_Desc *interface )
{
	if ( ( interface->InterfaceClass == USBCLASS_Miscellaneous ) && ( interface->InterfaceSubClass == 7 ) )
	{
		if ( interface->InterfaceProtocol == 1 )
		{
			return ( LEGACY_DVB_COMMAND );
		}

		if ( interface->InterfaceProtocol == 2 )
		{
			return ( LEGACY_DVB_MEDIA );
		}
	}

	if ( ( interface->InterfaceClass == USBCLASS_CDC_Control ) &&
		( interface->InterfaceSubClass == 0x0c ) && ( interface->InterfaceProtocol == 7 ) )
	{
		return ( LEGACY_DVB_EEM );
	}

	return ( 0 );
}

// --

static S32
ParseAssociation( const U8 *config, U32 size, struct LegacyDVBFunction *function )
{
	struct LegacyDVBFunction found;
	const struct USB2_Association_Desc *association;
	const struct USB2_Association_Desc *iad;
	const struct USB2_Interface_Desc *interface;
	enum LegacyDVBMember role;

	const U8 *desc;
	U32 first;
	U32 end;
	U32 length;
	U32 number;
	U32 offset;
	U32 seen;

	if ( ( size < 9 ) || ( config[0] != 9 ) || ( config[1] != DSCTYPE_Configuration ) ||
		( size != ( config[2] | ( (U32) config[3] << 8 ) ) ) )
	{
		return ( FALSE );
	}

	association = NULL;

	for ( offset = 9; offset + 2 <= size; offset += length )
	{
		desc = config + offset;
		length = desc[0];

		if ( ( length < 2 ) || ( length > size - offset ) )
		{
			return ( FALSE );
		}

		if ( desc[1] == DSCTYPE_Interface_Association )
		{
			iad = (const struct USB2_Association_Desc *) desc;

			if ( ( length != sizeof( *iad ) ) || ( ! iad->InterfaceCount ) ||
				( (U32) iad->FirstInterface + iad->InterfaceCount > config[4] ) )
			{
				return ( FALSE );
			}

			if ( ( iad->FunctionClass == USBCLASS_Miscellaneous ) &&
				( iad->FunctionSubClass == 7 ) && ( iad->FunctionProtocol == 1 ) )
			{
				if ( association )
				{
					return ( FALSE );
				}

				association = iad;
			}
		}
		else if ( ( desc[1] == DSCTYPE_Interface ) && ( length < sizeof( *interface ) ) )
		{
			return ( FALSE );
		}
	}

	if ( ( offset != size ) || ( ! association ) )
	{
		return ( FALSE );
	}

	found = (struct LegacyDVBFunction) {
		.FirstInterface = association->FirstInterface,
		.InterfaceCount = association->InterfaceCount,
		.Command = -1,
		.EEM = -1
	};
	first = found.FirstInterface;
	end = first + found.InterfaceCount;
	seen = 0;

	// Descriptor lengths are valid. Count each member's default alternate once.
	for ( offset = 9; offset < size; offset += length )
	{
		desc = config + offset;
		length = desc[0];

		if ( desc[1] == DSCTYPE_Interface_Association )
		{
			iad = (const struct USB2_Association_Desc *) desc;

			if ( ( iad != association ) && ( iad->FirstInterface < end ) &&
				( (U32) iad->FirstInterface + iad->InterfaceCount > first ) )
			{
				return ( FALSE );
			}
		}

		if ( desc[1] != DSCTYPE_Interface )
		{
			continue;
		}

		interface = (const struct USB2_Interface_Desc *) desc;
		number = interface->InterfaceNumber;

		if ( ( number < first ) || ( number >= end ) )
		{
			continue;
		}

		if ( desc < (const U8 *) association )
		{
			return ( FALSE );
		}

		if ( interface->AlternateSetting )
		{
			continue;
		}

		role = MemberRole( interface );

		if ( ( ! role ) || ( found.Members[number] ) ||
			( ( role == LEGACY_DVB_COMMAND ) && ( found.Command >= 0 ) ) ||
			( ( role == LEGACY_DVB_EEM ) && ( found.EEM >= 0 ) ) )
		{
			return ( FALSE );
		}

		found.Members[number] = role;
		seen++;

		if ( role == LEGACY_DVB_COMMAND )
		{
			found.Command = number;
		}
		else if ( role == LEGACY_DVB_EEM )
		{
			found.EEM = number;
		}
	}

	if ( ( found.Command < 0 ) || ( seen != found.InterfaceCount ) )
	{
		return ( FALSE );
	}

	*function = found;

	return ( TRUE );
}

// --

S32
Legacy_DVBDiscover( const struct LegacyTarget *target, struct LegacyDVBFunction *function )
{
	U8 *config;
	U32 size;
	S32 found;

	config = Legacy_Config( &target->Interface.FKT_ID, &size );

	if ( ! config )
	{
		return ( FALSE );
	}

	found = ParseAssociation( config, size, function );

	free( config );

	return ( found );
}

// --
