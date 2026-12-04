
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "All.h"

// --

#define NCM_CONTROL_OUT ( REQTYPE_Write | REQTYPE_Class | REQTYPE_Interface )
#define NCM_CONTROL_IN ( REQTYPE_Read | REQTYPE_Class | REQTYPE_Interface )
#define NCM_FORMAT_16 0
#define NCM_FORMAT_32 1
#define NCM_FORMAT_EXTENDED 2
#define NCM_HAS_NTB32 0x02
#define NCM_HAS_DATAGRAM_SIZE 0x08
#define NCM_HAS_CRC_MODE 0x10
#define NCM_HAS_RX_DATAGRAM_LIMIT 0x20
#define NCM_RX_DATAGRAM_LIMIT 64U
#define NCM_GET_CRC_MODE 0x89
#define NCM_SET_CRC_MODE 0x8a
#define NCM_GET_EXTENDED_MODE 0x8b
#define NCM_SET_EXTENDED_MODE 0x8c

// --

struct NCMLayout
{
	U32 Divisor;
	U32 Remainder;
	U32 Alignment;
	U32 NDP;
	U32 Frame;
};

// --

static U32
NCM_FitLayout( struct NCMLayout *layout, U16 format, U32 max_header, U32 mtu, U32 limit )
{
	U32 nth_size;
	U32 ndp_size;
	U32 ndp;
	U32 frame;
	U32 block;
	U32 align_mask;

	nth_size = format == NCM_FORMAT_16 ? NCM_NTH16_SIZE : NCM_NTH32_SIZE;
	ndp_size = format == NCM_FORMAT_EXTENDED ? NCM_NDPX_SIZE : format == NCM_FORMAT_32 ? NCM_NDP32_SIZE : NCM_NDP16_SIZE;
	align_mask = layout->Alignment - 1;
	ndp = ( nth_size + align_mask ) & ~align_mask;
	// Extended datagram offsets point forward from their own NDPX.
	frame = ndp + ndp_size + ( format == NCM_FORMAT_EXTENDED );
	frame = NCM_WorstFrameOffset( layout->Divisor, layout->Remainder, frame, max_header );
	block = frame + mtu;

	if ( block > limit )
	{
		if ( format == NCM_FORMAT_EXTENDED )
		{
			return ( 0 );
		}

		// Put the table after the datagram if the first layout does not fit.
		ndp = 0;
		frame = nth_size;
		frame = NCM_WorstFrameOffset( layout->Divisor, layout->Remainder, frame, max_header );
		block = ( ( frame + mtu + align_mask ) & ~align_mask ) + ndp_size;

		if ( block > limit )
		{
			return ( 0 );
		}
	}

	layout->NDP = ndp;
	layout->Frame = frame;

	return ( block );
}

// --

static U32
NCM_MBIMDatagramLimit( struct NCMLayout *layout, U16 format, U32 maximum, U32 limit )
{
	U32 lower;
	U32 upper;
	U32 size;

	lower = 0;
	upper = maximum;

	while ( lower < upper )
	{
		size = ( lower + upper + 1 ) / 2;

		if ( NCM_FitLayout( layout, format, 0, size, limit ) )
		{
			lower = size;
		}
		else
		{
			upper = size - 1;
		}
	}

	return ( lower );
}

// --

static S32
NCM_ConfigureCRC( struct devUnit *unit, U16 interface )
{
	U8 mode[2];
	S32 error;

	error = Wired_ControlRequest( unit, NCM_CONTROL_OUT, NCM_SET_CRC_MODE, 0, interface, NULL, 0 );

	if ( ! error )
	{
		return ( TRUE );
	}

	if ( error != USB2Err_Host_Stall )
	{
		return ( FALSE );
	}

	// A new SETUP packet clears a protocol stall. RX supports either CRC mode.
	return ( ( ! Wired_ControlRequest( unit, NCM_CONTROL_IN, NCM_GET_CRC_MODE, 0, interface, mode, sizeof( mode ) ) ) &&
		( CDC_Get16( mode ) <= 1 ) );
}

// --

S32
NCM_RestoreLegacy( struct devUnit *unit )
{
	struct USB2IFace *usb2;

	U8 mode[2];
	U16 interface;

	usb2 = unit->unit_IUSB2;
	interface = unit->unit_USBInterface->IFC_Num;

	if ( ( ! Wired_ControlRequest( unit, NCM_CONTROL_IN, NCM_GET_EXTENDED_MODE, 0, interface, mode, sizeof( mode ) ) ) &&
		( ! CDC_Get16( mode ) ) )
	{
		return ( TRUE );
	}

	// The mode field has the same encoding in SET and GET.
	if ( ( ! Wired_ControlRequest( unit, NCM_CONTROL_OUT, NCM_SET_EXTENDED_MODE, 0, interface, NULL, 0 ) ) &&
		( ! Wired_ControlRequest( unit, NCM_CONTROL_IN, NCM_GET_EXTENDED_MODE, 0, interface, mode, sizeof( mode ) ) ) &&
		( ! CDC_Get16( mode ) ) )
	{
		return ( TRUE );
	}

	return ( usb2->USB2_Ifc_SetAlt( unit->unit_USBRegister, unit->unit_CDCData, USB2_IFC_ALT_FORCE ) );
}

// --

S32
NCM_Configure( struct devUnit *unit, S32 extended )
{
	struct NCMLayout in;
	struct NCMLayout out;

	U8 parameters[28];
	U8 input_size[8];
	U8 datagram_size[2];
	U8 mode[2];
	U32 header;
	U32 mtu;
	U32 rx;
	U32 tx;
	U32 tx_size;
	U32 wire_size;
	U32 dss_limit;
	U32 dss_rx;
	U32 dss_tx;
	U16 interface;
	U16 formats;
	U16 format;
	U16 datagrams;
	U8 capabilities;
	S32 error;
	S32 mbim;

	interface = unit->unit_USBInterface->IFC_Num;
	mbim = unit->unit_CDCSubclass == CDC_SUBCLASS_MBIM;
	capabilities = mbim ? unit->unit_MBIMCapabilities : unit->unit_NCMCapabilities;
	header = mbim ? 0 : NCM_ETH_HEADER;
	mtu = header ? ETHERNET_MTU : unit->unit_MBIMMTU;
	wire_size = mtu + ( extended ? 4 : 0 );
	dss_rx = 0;
	dss_tx = 0;
	unit->unit_CDCNegotiating = TRUE;

	if ( ( mbim ) && ( Wired_ControlRequest( unit, NCM_CONTROL_OUT, 0x05, 0, interface, NULL, 0 ) ) )
	{
		return ( FALSE );
	}

	if ( ( extended ) && ( ( mbim ) || ( ! ( capabilities & NCM_HAS_EXTENDED ) ) ||
		( Wired_ControlRequest( unit, NCM_CONTROL_OUT, NCM_SET_EXTENDED_MODE, 1, interface, NULL, 0 ) ) ||
		( Wired_ControlRequest( unit, NCM_CONTROL_IN, NCM_GET_EXTENDED_MODE, 0, interface, mode, sizeof( mode ) ) ) ||
		( CDC_Get16( mode ) != 1 ) ) )
	{
		return ( FALSE );
	}

	if ( Wired_ControlRequest( unit, NCM_CONTROL_IN, 0x80, 0, interface, parameters, sizeof( parameters ) ) )
	{
		return ( FALSE );
	}

	formats = CDC_Get16( parameters + 2 );

	rx = CDC_Get32( parameters + 4 );

	tx = CDC_Get32( parameters + 16 );

	datagrams = CDC_Get16( parameters + 26 );

	in.Divisor = CDC_Get16( parameters + 8 );

	in.Remainder = CDC_Get16( parameters + 10 );

	in.Alignment = CDC_Get16( parameters + 12 );

	out.Divisor = CDC_Get16( parameters + 20 );

	out.Remainder = CDC_Get16( parameters + 22 );

	out.Alignment = CDC_Get16( parameters + 24 );

	rx = MIN( rx, NCM_RECEIVE_MAX );

	if ( ( CDC_Get16( parameters ) != sizeof( parameters ) ) || ( ( ! extended ) && ( ! ( formats & 1 ) ) ) ||
		( rx < 2048 ) || ( ! out.Divisor ) || ( out.Remainder >= out.Divisor ) ||
		( out.Alignment < 4 ) || ( out.Alignment & ( out.Alignment - 1 ) ) )
	{
		return ( FALSE );
	}

	if ( mbim )
	{
		// Keep the existing MBIM receive alignment requirements.
		in.Divisor = 1;
		in.Remainder = 0;
		in.Alignment = 4;
	}
	else if ( ( ! in.Divisor ) || ( in.Remainder >= in.Divisor ) ||
		( in.Alignment < 4 ) || ( in.Alignment & ( in.Alignment - 1 ) ) )
	{
		return ( FALSE );
	}

	if ( extended )
	{
		format = NCM_FORMAT_EXTENDED;

		tx_size = NCM_FitLayout( &out, format, NCM_MAX_ETH_HEADER, wire_size, MIN( tx, NCM_SEND_MAX ) );

		// In the default receive configuration the device strips the FCS.
		if ( ( ! tx_size ) || ( ! NCM_FitLayout( &in, format, header, mtu, rx ) ) )
		{
			return ( FALSE );
		}
	}
	else
	{
		format = ( formats & NCM_HAS_NTB32 ) ? NCM_FORMAT_32 : NCM_FORMAT_16;

		for( ;; )
		{
			tx_size = NCM_FitLayout( & out, format, header ? NCM_MAX_ETH_HEADER : 0, mtu, MIN( tx, NCM_SEND_MAX ) );

			if ( ( tx_size ) && ( NCM_FitLayout( & in, format, header, mtu, rx ) ) )
			{
				if ( ! ( formats & NCM_HAS_NTB32 ) )
				{
					break;
				}

				error = Wired_ControlRequest( unit, NCM_CONTROL_OUT, 0x84, format, interface, NULL, 0 );

				if ( ! error )
				{
					break;
				}

				if ( error != USB2Err_Host_Stall )
				{
					return ( FALSE );
				}
			}

			if ( format == NCM_FORMAT_16 )
			{
				return ( FALSE );
			}

			format = NCM_FORMAT_16;
		}
	}

	if ( mbim )
	{
		dss_limit = unit->unit_MBIMMaxSegment;

		if ( capabilities & NCM_HAS_DATAGRAM_SIZE )
		{
			dss_limit = MIN( dss_limit, ETHERNET_MTU );
		}

		dss_rx = NCM_MBIMDatagramLimit( &in, format, dss_limit, rx );
		dss_tx = NCM_MBIMDatagramLimit( &out, format, dss_limit, MIN( tx, NCM_SEND_MAX ) );

		if ( ( dss_rx < mtu ) || ( dss_tx < mtu ) )
		{
			return ( FALSE );
		}

		tx_size = NCM_FitLayout( &out, format, 0, dss_tx, MIN( tx, NCM_SEND_MAX ) );
	}

	CDC_Put32( input_size, rx );

	if ( ( ! mbim ) && ( capabilities & NCM_HAS_RX_DATAGRAM_LIMIT ) )
	{
		CDC_Put32( input_size + 4, NCM_RX_DATAGRAM_LIMIT );

		error = Wired_ControlRequest( unit, NCM_CONTROL_OUT, 0x86, 0, interface, input_size, sizeof( input_size ) );
	}
	else
	{
		error = USB2Err_Host_Stall;
	}

	if ( error == USB2Err_Host_Stall )
	{
		error = Wired_ControlRequest( unit, NCM_CONTROL_OUT, 0x86, 0, interface, input_size, 4 );
	}

	if ( ( error ) ||
		( ( ! mbim ) && ( ! extended ) && ( capabilities & NCM_HAS_CRC_MODE ) &&
		( ! NCM_ConfigureCRC( unit, interface ) ) ) )
	{
		return ( FALSE );
	}

	if ( ( capabilities & NCM_HAS_DATAGRAM_SIZE ) && ( ( ! mbim ) || ( unit->unit_MBIMMaxSegment >= ETHERNET_MTU ) ) )
	{
		CDC_Put16( datagram_size, ETHERNET_MTU );

		if ( Wired_ControlRequest( unit, NCM_CONTROL_OUT, 0x88, 0, interface, datagram_size, sizeof( datagram_size ) ) )
		{
			return ( FALSE );
		}
	}

	unit->unit_MBIMDSSRxLimit = dss_rx;
	unit->unit_MBIMDSSTxLimit = dss_tx;
	unit->unit_CDCReceiveSize = rx;
	unit->unit_CDCSendSize = MAX( ETHERNET_MTU, tx_size );
	unit->unit_NCMTxDatagrams = datagrams ? MIN( datagrams, WIRED_MAX_TX_FRAMES ) : WIRED_MAX_TX_FRAMES;

	if ( ( extended ) || ( WIRED_TX_BATCH_ENABLED( unit ) ) )
	{
		unit->unit_CDCSendSize = MIN( tx, NCM_SEND_MAX );
	}
	unit->unit_NCMOutMax = tx;
	unit->unit_NCMFormat32 = format == NCM_FORMAT_32;
	unit->unit_NCMExtended = extended;
	unit->unit_NCMSequence = 0;
	unit->unit_NCMNDP = out.NDP;
	unit->unit_NCMFrame = out.Frame;
	unit->unit_NCMTxAlignment = out.Alignment;
	unit->unit_NCMTxDivisor = out.Divisor;
	unit->unit_NCMTxRemainder = out.Remainder;
	unit->unit_NCMRxAlignment = in.Alignment;

	if ( extended )
	{
		rx = NCM_WorstFrameOffset( in.Divisor, in.Remainder, in.NDP + NCM_NDPX_SIZE + 1, NCM_MAX_ETH_HEADER );

		unit->unit_NCMRx.MaximumCoalesced = rx < unit->unit_CDCReceiveSize ? unit->unit_CDCReceiveSize - rx : 0;
	}

	return ( TRUE );
}

// --
