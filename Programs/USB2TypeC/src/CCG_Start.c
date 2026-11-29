
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "TypeC.h"

// --

S32
CCG_Start( struct UCSI *ucsi )
{
	U8 data;
	U32 attempt;

	data = 2;

	if ( ! ucsi->Write( ucsi->Context, 0x0039, &data, 1 ) )
	{
		return ( UCSI_IO );
	}

	data = 1;

	if ( ! ucsi->Write( ucsi->Context, 0x0039, &data, 1 ) )
	{
		return ( UCSI_IO );
	}

	for( attempt = 0; attempt < 10; attempt++ )
	{
		ucsi->Delay( ucsi->Context );

		if ( ! ucsi->Read( ucsi->Context, CCG_INTERRUPT, &data, 1 ) )
		{
			return ( UCSI_IO );
		}

		data &= CCG_UCSI_EVENT | 1;

		if ( ! data )
		{
			return ( UCSI_OK );
		}

		if ( ! ucsi->Write( ucsi->Context, CCG_INTERRUPT, &data, 1 ) )
		{
			return ( UCSI_IO );
		}
	}

	return ( UCSI_TIMEOUT );
}

// --
