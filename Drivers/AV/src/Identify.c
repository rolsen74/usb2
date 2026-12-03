
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/AV.h"

// --

U8 *
AV_GetConfig( struct AVFunction *av, U32 *size )
{
	U8 *data;

	if ( ( av->USB->USB2_Attr_Get( av->Info.FunctionID, USB2Tag_Attr_ConfigSize,
		size, sizeof( *size ) ) != sizeof( *size ) ) || ( *size < 9 ) || ( *size > 65535 ) )
	{
		return ( NULL );
	}

	data = IExec->AllocVecTags( *size, TAG_END );

	if ( ( data ) &&
		( av->USB->USB2_Attr_Get( av->Info.FunctionID, USB2Tag_Attr_ConfigDesc, data, *size ) != *size ) )
	{
		IExec->FreeVec( data );

		data = NULL;
	}

	return ( data );
}

// --

S32
AV_Identify( struct AVFunction *av )
{
	const U8 *desc;
	U8 *config;

	U32 size;
	U32 length;
	U32 bulk;
	U32 controls;
	U32 members;
	U32 first;
	U32 limit;
	U32 declared;
	U32 version;
	U8 seen[32];
	U8 bit;
	S32 associated;
	S32 in_scope;
	S32 in_control;
	S32 active_control;
	S32 valid;

	config = AV_GetConfig( av, &size );

	if ( ! config )
	{
		return ( FALSE );
	}

	for ( declared = 0; declared < sizeof( seen ); declared++ )
	{
		seen[declared] = 0;
	}

	bulk = 0;
	controls = 0;
	members = 0;
	limit = 0;
	version = 0;
	associated = FALSE;
	in_scope = FALSE;
	in_control = FALSE;
	active_control = FALSE;
	valid = FALSE;

	for ( desc = config; size; desc += length, size -= length )
	{
		length = desc[0];

		if ( ( length < 2 ) || ( length > size ) )
		{
			goto bailout;
		}

		if ( desc[1] == DSCTYPE_Interface_Association )
		{
			if ( ( length < 8 ) || ( ! desc[3] ) || ( (U32) desc[2] + desc[3] > 256 ) )
			{
				goto bailout;
			}

			first = desc[2];
			limit = first + desc[3];

			for ( declared = first; declared < limit; declared++ )
			{
				bit = 1U << ( declared & 7 );

				if ( seen[declared >> 3] & bit )
				{
					goto bailout;
				}

				seen[declared >> 3] |= bit;
			}

			in_scope = ( first <= av->Info.InterfaceNumber ) && ( av->Info.InterfaceNumber < limit );
			in_control = FALSE;
			active_control = FALSE;

			if ( in_scope )
			{
				if ( ( desc[4] != USBCLASS_AV_Device ) || ( desc[5] ) || ( desc[6] ) )
				{
					goto bailout;
				}

				associated = TRUE;
				av->FirstInterface = first;
				av->InterfaceCount = desc[3];
			}
		}

		if ( ! in_scope )
		{
			continue;
		}

		if ( ( desc[1] == DSCTYPE_Interface ) && ( length >= 9 ) )
		{
			if ( ( desc[2] < av->FirstInterface ) || ( desc[2] >= limit ) )
			{
				in_scope = FALSE;
				continue;
			}

			in_control = ( desc[2] == av->Info.InterfaceNumber ) && ( desc[5] == USBCLASS_AV_Device ) &&
				( av->LegacyProfile ? ( ! desc[6] && ! desc[7] ) :
					( ( desc[6] == USB2_AV_CONTROL_SUBCLASS ) && ( desc[7] == USB2_AV_PROTOCOL_1_0 ) ) );
			active_control = ( in_control ) && ( desc[3] == 1 ) && ( desc[4] == 2 );

			if ( ! desc[3] )
			{
				if ( in_control )
				{
					controls++;
				}
				else if ( ( desc[5] != USBCLASS_AV_Device ) || ( desc[7] != USB2_AV_PROTOCOL_1_0 ) ||
					( ( desc[6] != USB2_AV_AUDIO_SUBCLASS ) && ( desc[6] != USB2_AV_VIDEO_SUBCLASS ) ) )
				{
					goto bailout;
				}

				members++;
			}
		}
		else if ( ( in_control ) && ( desc[1] == 0x21 ) && ( length == 4 ) )
		{
			declared = desc[2] | ( (U32) desc[3] << 8 );

			if ( ( av->LegacyProfile ) && ( ( declared != 0x0100 ) || ( version && version != declared ) ) )
			{
				goto bailout;
			}

			version = declared;
		}
		else if ( ( active_control ) && ( desc[1] == DSCTYPE_EndPoint ) && ( length >= 7 ) &&
			( ( desc[3] & EPATT_Type_Mask ) == EPATT_Type_Bulk ) && ( desc[2] & EPADR_EndPoint_Mask ) )
		{
			bulk |= desc[2] & EPADR_Dir_In ? 1 : 2;
		}
	}

	valid = ( associated ) && ( members == av->InterfaceCount ) && ( controls == 1 ) &&
		( bulk == 3 ) && ( ! av->LegacyProfile || version == 0x0100 );

bailout:
	IExec->FreeVec( config );

	return ( valid );
}

// --
