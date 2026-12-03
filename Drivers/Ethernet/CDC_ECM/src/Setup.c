
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "All.h"

// --

static S32
ECM_HexDigit( const U8 *character )
{
	U8 value;

	value = character[0];

	if ( character[1] )
	{
		return ( -1 );
	}

	if ( ( value >= '0' ) && ( value <= '9' ) )
	{
		return ( value - '0' );
	}

	value |= 0x20;

	if ( ( value >= 'a' ) && ( value <= 'f' ) )
	{
		return ( value - 'a' + 10 );
	}

	return ( -1 );
}

// --

static S32
ECM_ReadMAC( struct devUnit *unit )
{
	static const U8 zero[6] = { 0 };

	U8 language[4];
	U8 string[26];
	U32 index;
	S32 high;
	S32 low;

	if ( ( Wired_ControlRequest( unit, REQTYPE_Read, REQCODE_Get_Descriptor,
		DSCTYPE_String << 8, 0, language, sizeof( language ) ) ) ||
		( language[0] < 4 ) || ( language[1] != DSCTYPE_String ) )
	{
		return ( FALSE );
	}

	if ( ( Wired_ControlRequest( unit, REQTYPE_Read, REQCODE_Get_Descriptor,
		( DSCTYPE_String << 8 ) | unit->unit_ECMMAC, language[2] | ( (U16) language[3] << 8 ),
		string, sizeof( string ) ) ) || ( string[0] != sizeof( string ) ) || ( string[1] != DSCTYPE_String ) )
	{
		return ( FALSE );
	}

	for( index = 0; index < 6; index++ )
	{
		high = ECM_HexDigit( string + 2 + index * 4 );

		low = ECM_HexDigit( string + 4 + index * 4 );

		if ( ( high < 0 ) || ( low < 0 ) )
		{
			return ( FALSE );
		}

		unit->unit_DefaultAddress[index] = ( high << 4 ) | low;
	}

	return ( ( ! ( unit->unit_DefaultAddress[0] & 1 ) ) &&
		( memcmp( unit->unit_DefaultAddress, zero, sizeof( zero ) ) != 0 ) );
}

// --

int
Driver_Setup( struct devUnit *unit )
{
	if ( unit->unit_CDCSubclass == CDC_SUBCLASS_RNDIS )
	{
		return ( RNDIS_Setup( unit ) );
	}

	if ( unit->unit_CDCSubclass == CDC_SUBCLASS_EEM )
	{
		return ( Wired_LocalMAC( unit ) );
	}

	if ( unit->unit_CDCSubclass == CDC_SUBCLASS_MBIM )
	{
		return ( MBIM_Setup( unit ) );
	}

	if ( ! ECM_ReadMAC( unit ) )
	{
		return ( FALSE );
	}

	memcpy( unit->unit_CurrentAddress, unit->unit_DefaultAddress, 6 );

	// Directed, broadcast and all multicast. SANA-II filters multicast in software.
	if ( ( ( unit->unit_CDCSubclass == CDC_SUBCLASS_ECM ) || ( unit->unit_NCMCapabilities & 1 ) ) &&
		( Wired_ControlRequest( unit, REQTYPE_Write | REQTYPE_Class | REQTYPE_Interface,
		0x43, 0x000e, unit->unit_USBInterface->IFC_Num, NULL, 0 ) ) )
	{
		return ( FALSE );
	}

	if ( unit->unit_NCMExtended )
	{
		NCM_ConfigureMedium( unit );
	}

	unit->unit_ControlNeedsSetup = FALSE;

	return ( TRUE );
}

// --

S32
Wired_SetMacAddress( struct devUnit *unit, const U8 *address )
{
	return ( memcmp( unit->unit_DefaultAddress, address, 6 ) == 0 );
}

// --
