
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "All.h"

// --

U32
NCM_TxEthernetHeader( const U8 *frame, U32 length )
{
	U32 header;
	U16 type;

	header = NCM_ETH_HEADER;

	if ( length < header )
	{
		return ( 0 );
	}

	type = NCM_GetNetwork16( frame + header - 2 );

	while( ( type == NCM_ETHERTYPE_VLAN ) || ( type == NCM_ETHERTYPE_SERVICE_VLAN ) )
	{
		header += NCM_VLAN_SIZE;

		if ( ( header > length ) || ( header > NCM_MAX_ETH_HEADER ) )
		{
			return ( 0 );
		}

		type = NCM_GetNetwork16( frame + header - 2 );
	}

	return ( header );
}

// --

S32
NCM_InsertTxVLAN( const struct devUnit *unit, const U8 *frame, U16 command )
{
	return ( ( unit->unit_NCMTxVLAN ) &&
		( ( unit->unit_NCMTxFCS ) || ( NCM_TX_CHECKSUM_COMMAND( command ) ) ) &&
		( NCM_GetNetwork16( frame + 12 ) == NCM_ETHERTYPE_VLAN ) );
}

// --

U32
NCM_FrameOffset( U32 divisor, U32 remainder, U32 start, U32 header )
{
	return ( start + ( remainder + divisor - ( start + header ) % divisor ) % divisor );
}

// --

U32
NCM_WorstFrameOffset( U32 divisor, U32 remainder, U32 start, U32 max_header )
{
	U32 header;
	U32 offset;
	U32 worst;

	worst = start;

	for( header = max_header ? NCM_ETH_HEADER : 0; header <= max_header; header += NCM_VLAN_SIZE )
	{
		offset = NCM_FrameOffset( divisor, remainder, start, header );

		worst = MAX( worst, offset );
	}

	return ( worst );
}

// --
