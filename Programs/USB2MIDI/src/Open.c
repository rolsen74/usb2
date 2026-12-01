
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

struct USB2_Interface *
MIDI_LiveInterface( const struct USB2_Interface *ifc )
{
	struct USB2_Interface *live;

	live = USB2_Ifc_FindTags( USB2Tag_Find_FunctionID, &ifc->FKT_ID,
		USB2Tag_Find_InterfaceNumber, ifc->IFC_Num, USB2Tag_Find_SeeClaimed, TRUE, TAG_END );

	return ( ( live && live->IFC_ID == ifc->IFC_ID ) ? live : NULL );
}

// --

S32
MIDI_Run( struct USB2_Interface *ifc, const U8 *data, U32 size, U8 version, U8 alt, U8 address )
{
	struct USB2_Register *reg;
	struct USB2_Interface *live;
	struct USB2_EPResource *ep;
	struct Message *message;

	S32 result;
	U8 previous;
	U8 type;

	reg = USB2_Reg_RegisterTags( USB2Tag_Reg_InterfaceID, & ifc->IFC_ID,
		USB2Tag_Reg_Title, "USB2MIDI streaming", TAG_END );

	if ( ! reg )
	{
		FPrintf( ErrorOutput(), "Could not claim the MIDI streaming interface.\n" );

		return ( RETURN_FAIL );
	}

	result = RETURN_FAIL;
	previous = alt;
	type = EPATT_Type_Bulk;

	if ( address )
	{
		type = MIDI_CheckEndpoint( ifc, reg, alt, address );

		if ( ! type )
		{
			FPrintf( ErrorOutput(), "MIDI endpoint 0x%02lx has no valid Group Terminal Block mapping.\n", (U32) address );

			goto bailout;
		}

		if ( ! MIDI_ReadInterface( reg->Res_Control, ifc->IFC_Num, REQCODE_Get_Interface, 0, &previous, 1 ) )
		{
			FPrintf( ErrorOutput(), "Could not read the current MIDI alternate setting.\n" );

			goto bailout;
		}
	}

	live = MIDI_LiveInterface( ifc );

	if ( ( ! live ) || ( ! USB2_Ifc_SetAlt( reg, live, alt ) ) )
	{
		FPrintf( ErrorOutput(), "Could not select MIDI alternate setting %lu.\n", (U32) alt );

		goto bailout;
	}

	ep = USB2_EPRes_ObtainTags( reg, USB2Tag_EPRes_InterfaceNr, ifc->IFC_Num,
		USB2Tag_EPRes_EPType, (U32) type, USB2Tag_EPRes_EPDirection, data ? EPADR_Dir_Out : EPADR_Dir_In,
		address ? USB2Tag_EPRes_EndPointNr : TAG_IGNORE, (U32) address,
		USB2Tag_EPRes_BufferSize, MIDI_BUFFER, TAG_END );

	if ( ( ! ep ) && ( version == 2 ) && ( ! address ) )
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

	if ( ( previous != alt ) && ( ! USB2_Ifc_SetAlt( reg, live, previous ) ) )
	{
		FPrintf( ErrorOutput(), "Could not restore MIDI alternate setting %lu.\n", (U32) previous );

		result = RETURN_FAIL;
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
