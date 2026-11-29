
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include <proto/dos.h>
#include <string.h>
#include "SDR.h"

// --

static S32
MatchString( USB2_ID id, U32 tag, const char *text )
{
	U8 descriptor[64];
	U32 size;
	U32 index;

	size = strlen( text ) * 2 + 2;

	if ( ( USB2_Attr_Get( id, tag, descriptor, sizeof( descriptor ) ) != size ) ||
		( descriptor[0] != size ) || ( descriptor[1] != DSCTYPE_String ) )
	{
		return ( FALSE );
	}

	for( index = 2; index < size; index += 2 )
	{
		if ( ( descriptor[index] != (U8) *text++ ) || ( descriptor[index + 1] ) )
		{
			return ( FALSE );
		}
	}

	return ( TRUE );
}

// --

static enum SDRBoard
ReceiverBoard( USB2_ID id )
{
	if ( MatchString( id, USB2Tag_Attr_ManufacturerStr, "RTLSDRBlog" ) )
	{
		if ( MatchString( id, USB2Tag_Attr_ProductStr, "Blog V4" ) )
		{
			return ( SDR_BOARD_BLOG_V4 );
		}

		if ( MatchString( id, USB2Tag_Attr_ProductStr, "Blog V4L" ) )
		{
			return ( SDR_BOARD_BLOG_V4_LITE );
		}
	}

	return ( SDR_BOARD_STANDARD );
}

// --

struct USB2_EPResource *
SDR_OpenIQ( struct USB2_Register *reg, U8 endpoint, const struct SDRTuning *tuning, U32 requests )
{
	struct USB2_EPResource *bulk;
	struct USB2_EPResource *control;
	enum SDRBoard board;

	U32 intermediate;

	if ( ( ! SDR_ValidTuning( tuning ) ) || ( ( tuning->TunerAddress != SDR_R820T_ADDRESS ) &&
		( tuning->TunerAddress != SDR_R828D_ADDRESS ) ) )
	{
		return ( NULL );
	}

	intermediate = ( tuning->Bandwidth > 6000000 ) ? 4570000U : SDR_IF_HZ;

	board = ReceiverBoard( reg->FKT_ID );

	bulk = USB2_EPRes_ObtainTags( reg,
		USB2Tag_EPRes_InterfaceNr, 0,
		USB2Tag_EPRes_EndPointNr, endpoint,
		USB2Tag_EPRes_EPType, EPATT_Type_Bulk,
		USB2Tag_EPRes_NrOfIORequest, requests,
		TAG_END );

	if ( ! bulk )
	{
		Printf( "Could not open the SDR Bulk IN endpoint $%02lx.\n", (U32) endpoint );

		return ( NULL );
	}

	control = reg->Res_Control;

	if ( SDR_PowerOn( control ) )
	{
		goto bailout;
	}

	if ( ! SDR_ConfigureIQ( control, tuning, intermediate ) )
	{
		goto power_down;
	}

	if ( SDR_SetI2CGate( control, TRUE ) )
	{
		SDR_SetI2CGate( control, FALSE );

		goto power_down;
	}

	if ( ! SDR_R820T_Tune( control, tuning, intermediate, board ) )
	{
		SDR_SetI2CGate( control, FALSE );

		SDR_CloseIQ( control, bulk, tuning->TunerAddress, 0, FALSE );

		return ( NULL );
	}

	if ( SDR_SetI2CGate( control, FALSE ) )
	{
		SDR_CloseIQ( control, bulk, tuning->TunerAddress, 0, FALSE );

		return ( NULL );
	}

	return ( bulk );

power_down:
	SDR_PowerOff( control );

bailout:
	USB2_EPRes_Release( bulk );

	return ( NULL );
}

// --
