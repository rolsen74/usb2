
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "All.h"

// --

S32
NCM_QueryTxCapabilities( const struct devUnit *unit, struct IOSana2Req *request )
{
	struct USB2NCMTxCapabilities capabilities;

	U32 capacity;

	if ( ( ! request->ios2_Data ) || ( request->ios2_DataLength != sizeof( capabilities ) ) )
	{
		return ( S2ERR_BAD_ARGUMENT );
	}

	memcpy( & capabilities.Version, request->ios2_Data, sizeof( capabilities.Version ) );

	if ( capabilities.Version != USB2_NCM_TX_CAPABILITIES_VERSION )
	{
		return ( S2ERR_BAD_ARGUMENT );
	}

	capacity = unit->unit_USBBulkOut ? unit->unit_USBBulkOut->BufferSize : 0;

	capabilities.MaximumFrameSize = NCM_MaxSegmentedFrame( unit, capacity, FALSE );

	capabilities.MaximumFrameSizeWithVLANInsertion = NCM_MaxSegmentedFrame( unit, capacity, TRUE );

	capabilities.SegmentationMask = capabilities.MaximumFrameSize ? unit->unit_NCMTxLSO : 0;
	capabilities.MaximumSegmentSize = capabilities.SegmentationMask ? ETHERNET_MTU : 0;

	memcpy( request->ios2_Data, & capabilities, sizeof( capabilities ) );

	return ( S2ERR_NO_ERROR );
}

// --
