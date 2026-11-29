
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "MIDI.h"

// --

static BOOL
MIDI_FindAlternate( struct USB2_Interface *ifc, U8 version, U8 *alt )
{
	const U8 *setting;
	U8 *config;
	U32 size;
	BOOL found;

	config = MIDI_LoadConfig( ifc, & size );

	if ( ! config )
	{
		return ( FALSE );
	}

	setting = MIDI_FindSetting( config, size, ifc->IFC_Num, version );
	found = ( setting != NULL );

	if ( found )
	{
		*alt = setting[3];
	}

	FreeVec( config );

	return ( found );
}

// --

BOOL
MIDI_Find( U32 index, struct USB2_Interface *ifc, U8 version, U8 *alt )
{
	U32 candidate;

	for( candidate = 0; ; candidate++ )
	{
		if ( USB2_Ifc_FindTags( USB2Tag_Find_Class, USBCLASS_Audio, USB2Tag_Find_SubClass, MIDI_SUBCLASS,
			USB2Tag_Find_Index, candidate, USB2Tag_Find_SeeClaimed, TRUE, USB2Tag_Find_Copy, ifc, TAG_END ) != ifc )
		{
			return ( FALSE );
		}

		if ( MIDI_FindAlternate( ifc, version, alt ) )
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

S32
MIDI_Run( struct USB2_Interface *ifc, const U8 *data, U32 size, U8 version, U8 alt )
{
	struct USB2_Register *reg;
	struct USB2_EPResource *ep;
	struct Message *message;

	S32 result;

	reg = USB2_Reg_RegisterTags( USB2Tag_Reg_InterfaceID, & ifc->IFC_ID,
		USB2Tag_Reg_Title, "USB2MIDI streaming", TAG_END );

	if ( ! reg )
	{
		FPrintf( ErrorOutput(), "Could not claim the MIDI streaming interface.\n" );

		return ( RETURN_FAIL );
	}

	result = RETURN_FAIL;

	if ( ! USB2_Ifc_SetAlt( reg, ifc, alt ) )
	{
		FPrintf( ErrorOutput(), "Could not select MIDI alternate setting %lu.\n", (U32) alt );

		goto bailout;
	}

	ep = USB2_EPRes_ObtainTags( reg, USB2Tag_EPRes_InterfaceNr, ifc->IFC_Num,
		USB2Tag_EPRes_EPType, EPATT_Type_Bulk, USB2Tag_EPRes_EPDirection, data ? EPADR_Dir_Out : EPADR_Dir_In,
		USB2Tag_EPRes_BufferSize, MIDI_BUFFER, TAG_END );

	if ( ( ! ep ) && ( version == 2 ) )
	{
		ep = USB2_EPRes_ObtainTags( reg, USB2Tag_EPRes_InterfaceNr, ifc->IFC_Num,
			USB2Tag_EPRes_EPType, EPATT_Type_Interrupt, USB2Tag_EPRes_EPDirection, data ? EPADR_Dir_Out : EPADR_Dir_In,
			USB2Tag_EPRes_BufferSize, MIDI_BUFFER, TAG_END );
	}

	if ( ep )
	{
		result = MIDI_Transfer( reg, ep, data, size, version );

		USB2_EPRes_Release( ep );
	}
	else
	{
		FPrintf( ErrorOutput(), "The MIDI interface has no usable %s endpoint.\n", data ? "OUT" : "IN" );
	}

bailout:
	while( ( message = GetMsg( reg->Stack_MsgPort ) ) )
	{
		ReplyMsg( message );
	}

	USB2_Reg_Unregister( reg );

	return ( result );
}

// --
