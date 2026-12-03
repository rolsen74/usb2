
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "usb2_all.h"

// --

#define AUDIO_HRL_CAPABILITY    0x12
#define AUDIO_BRL_PROTOCOL      0x20
#define AUDIO_HRL_PROTOCOL      0x40
#define AUDIO_HRL_SWITCH        0xff
#define AUDIO_HRL_PULL          0x02
#define AUDIO_HRL_CONTAINER     0xff
#define AUDIO_HRL_HEADER_SIZE   10

// --

SEC_CODE static U32
HRLWord( const U8 *data )
{
	return ( data[0] | ( (U32) data[1] << 8 ) );
}

// --

SEC_CODE static S32
HRLDescriptorsValid( const U8 *data, const U8 *end )
{
	while( data < end )
	{
		if ( ( end - data < 2 ) || ( data[0] < 2 ) || ( data[0] > end - data ) )
		{
			return ( FALSE );
		}

		data += data[0];
	}

	return ( TRUE );
}

// --

SEC_CODE static S32
HRLBaseAudio( const U8 *iad )
{
	return ( ( iad[0] == 8 ) && ( iad[1] == DSCTYPE_Interface_Association ) &&
		( iad[3] ) && ( (U32) iad[2] + iad[3] <= 256 ) &&
		( iad[4] == USBCLASS_Audio ) && ( iad[5] == 0 ) && ( iad[6] == AUDIO_BRL_PROTOCOL ) );
}

// --

SEC_CODE static const U8 *
HRLBaseSpan( const U8 *config, const U8 *end, const U8 *iad, const U8 **base )
{
	const U8 *data;
	const U8 *span_end;

	U32 first;
	U32 last;
	U32 next;
	U32 number;

	first = iad[2];
	last = first + iad[3];
	next = first;
	*base = NULL;
	span_end = NULL;

	for( data = config + config[0]; data < end; data += data[0] )
	{
		if ( data[1] == DSCTYPE_Interface_Association )
		{
			if ( ( data != iad ) && ( data[0] >= 8 ) &&
				( data[2] < last ) && ( (U32) data[2] + data[3] > first ) )
			{
				return ( NULL );
			}

			if ( ( *base ) && ( ! span_end ) )
			{
				span_end = data;
			}
		}

		if ( data[1] != DSCTYPE_Interface )
		{
			continue;
		}

		if ( data[0] != 9 )
		{
			return ( NULL );
		}

		number = data[2];

		if ( ( number < first ) || ( number >= last ) )
		{
			if ( ( *base ) && ( ! span_end ) )
			{
				span_end = data;
			}

			continue;
		}

		if ( ( data < iad ) || ( span_end ) || ( data[5] != USBCLASS_Audio ) ||
			( data[6] != ( number == first ? 1 : 2 ) ) || ( data[7] != AUDIO_BRL_PROTOCOL ) )
		{
			return ( NULL );
		}

		if ( ! data[3] )
		{
			if ( number != next )
			{
				return ( NULL );
			}

			if ( ! *base )
			{
				*base = data;
			}

			next++;
		}
		else if ( number + 1U != next )
		{
			return ( NULL );
		}
	}

	return ( next == last ? ( span_end ? span_end : end ) : NULL );
}

// --

SEC_CODE static S32
HRLStandardMatch( const U8 *iad, const U8 *base, const U8 *base_end, const U8 *high, const U8 *high_end )
{
	U32 index;
	U32 protocol;
	U32 descriptor_kind;
	S32 generic;

	// The container starts with its IAD and AudioControl interface.
	if ( ( high_end - high < 17 ) || ( high[0] != 8 ) || ( high[1] != DSCTYPE_Interface_Association ) ||
		( high[8] != 9 ) || ( high[9] != DSCTYPE_Interface ) )
	{
		return ( FALSE );
	}

	for( index = 0; index < 8; index++ )
	{
		if ( high[index] != ( index == 6 ? AUDIO_HRL_PROTOCOL : iad[index] ) )
		{
			return ( FALSE );
		}
	}

	high += 8;
	descriptor_kind = 0;
	generic = TRUE;

	while( ( base < base_end ) || ( high < high_end ) )
	{
		while( ( base < base_end ) && ( ( base[1] == 0x24 ) || ( base[1] == 0x25 ) ) )
		{
			if ( base[0] < 3 )
			{
				return ( FALSE );
			}

			base += base[0];
		}

		while( ( high < high_end ) && ( high[1] == 0x21 ) )
		{
			if ( ( high[0] < 6 ) || ( high[0] != 4U + 2U * high[3] ) || ( high[2] != descriptor_kind ) )
			{
				return ( FALSE );
			}

			generic = TRUE;
			high += high[0];
		}

		if ( ! generic )
		{
			return ( FALSE );
		}

		if ( ( base == base_end ) || ( high == high_end ) )
		{
			break;
		}

		if ( ( base[0] != high[0] ) || ( base[1] != high[1] ) )
		{
			return ( FALSE );
		}

		// Require AC_GENERIC and a class-specific descriptor list on each active AS setting.
		protocol = base[0];

		if ( ( base[1] == DSCTYPE_Interface ) && ( base[0] == 9 ) )
		{
			protocol = 7;
			descriptor_kind = high[6];
			generic = ( high[6] == 2 ) && ( ! high[3] );
		}
		else if ( ( base[1] != DSCTYPE_Interface ) && ( base[1] != DSCTYPE_EndPoint ) &&
			( base[1] != 0x30 ) && ( base[1] != 0x31 ) )
		{
			return ( FALSE );
		}

		for( index = 0; index < base[0]; index++ )
		{
			if ( high[index] != ( index == protocol ? AUDIO_HRL_PROTOCOL : base[index] ) )
			{
				return ( FALSE );
			}
		}

		base += base[0];
		high += high[0];
	}

	return ( ( base == base_end ) && ( high == high_end ) );
}

// --

SEC_CODE static S32
HRLTransfer( struct USBBase *usbbase, struct USB2_IORequest *ioreq, struct USB2_SetupData *sd,
	U32 interface, U32 request, U32 read, U8 *data, U32 length )
{
	sd->RequestType = ( read ? REQTYPE_Read : REQTYPE_Write ) | REQTYPE_Class | REQTYPE_Interface;
	sd->RequestCode = request;
	sd->Value = 0;
	sd->Index = LE_SWAP16( interface );
	sd->Length = LE_SWAP16( length );
	ioreq->io_Command = read ? CMD_READ : CMD_WRITE;
	ioreq->io_SetupData = sd;
	ioreq->io_SetupLength = sizeof( *sd );
	ioreq->io_Data = data;
	ioreq->io_Length = length;

	IO_DO( ioreq );

	ioreq->io_Data = NULL;
	ioreq->io_Length = 0;

	return ( ( ! ioreq->io_Error ) && ( ioreq->io_Actual == length ) );
}

// --

SEC_CODE static S32
HRLReadContainer( struct USBBase *usbbase, struct USB2_IORequest *ioreq, struct USB2_SetupData *sd,
	const U8 *cap, U8 *data, U32 size )
{
	U8 address[12];

	MEM_SET( address, 0, sizeof( address ) );

	address[0] = cap[9];
	address[1] = cap[10];
	address[4] = 6; // Extended Descriptor attribute.

	// Enumeration owns the control endpoint until the function is published.
	return ( ( HRLTransfer( usbbase, ioreq, sd, cap[4], AUDIO_HRL_PULL, FALSE, address, sizeof( address ) ) ) &&
		( HRLTransfer( usbbase, ioreq, sd, cap[4], AUDIO_HRL_PULL, TRUE, data, size ) ) );
}

// --

SEC_CODE static S32
HRLContainerValid( const U8 *data, const U8 *cap, U32 size )
{
	return ( ( HRLWord( data ) == size ) && ( HRLWord( data + 2 ) == 1 ) &&
		( HRLWord( data + 4 ) == AUDIO_HRL_CONTAINER ) &&
		( data[6] == cap[9] ) && ( data[7] == cap[10] ) );
}

// --

SEC_CODE static S32
HRLInstall( struct USBBase *usbbase, struct RealFunctionNode *fn, const U8 *iad, const U8 *base, const U8 *base_end,
	const U8 *high, const U8 *high_end )
{
	const U8 *old;
	U8 *config;

	U32 prefix;
	U32 replacement;
	U32 suffix;
	U32 length;

	old = (PTR) fn->fkt_Config_Desc_Buf;
	prefix = base - old;
	replacement = high_end - high - 8;
	suffix = old + fn->fkt_Config_Desc_Size - base_end;
	length = prefix + replacement + suffix;

	if ( ( high_end - high < 8 ) || ( length > 65535 ) || ( ! HRLDescriptorsValid( high, high_end ) ) ||
		( ! HRLStandardMatch( iad, base, base_end, high, high_end ) ) )
	{
		return ( FALSE );
	}

	config = MEM_ALLOCIOBUFFER( length + sizeof( struct USB2_Descriptor ), TRUE );

	if ( ! config )
	{
		return ( FALSE );
	}

	MEM_COPY( (PTR) old, config, prefix );

	config[iad - old + 6] = AUDIO_HRL_PROTOCOL;

	MEM_COPY( (PTR) ( high + 8 ), config + prefix, replacement );

	if ( suffix )
	{
		MEM_COPY( (PTR) base_end, config + prefix + replacement, suffix );
	}

	config[2] = length;
	config[3] = length >> 8;

	SEMAPHORE_OBTAIN( &usbbase->usb_Fkt_Semaphore );

	SEMAPHORE_OBTAIN( &usbbase->usb_LockSemaphore );

	fn->fkt_Config_Desc_Buf = (PTR) config;
	fn->fkt_Config_Desc_Size = length;

	SEMAPHORE_RELEASE( &usbbase->usb_LockSemaphore );

	SEMAPHORE_RELEASE( &usbbase->usb_Fkt_Semaphore );

	MEM_FREEIOBUFFER( (PTR) old );

	return ( TRUE );
}

// --

SEC_CODE static S32
HRLSwitch( struct USBBase *usbbase, struct RealFunctionNode *fn, struct USB2_IORequest *ioreq,
	struct USB2_SetupData *sd, const U8 *cap, const U8 *iad, const U8 *base, const U8 *base_end )
{
	U8 header[AUDIO_HRL_HEADER_SIZE];
	U8 *container;
	U8 mode;
	S32 result;
	U32 size;

	if ( ! HRLTransfer( usbbase, ioreq, sd, cap[4], AUDIO_HRL_SWITCH, TRUE, &mode, 1 ) )
	{
		return ( FALSE );
	}

	if ( mode == AUDIO_BRL_PROTOCOL )
	{
		mode = AUDIO_HRL_PROTOCOL;

		if ( ! HRLTransfer( usbbase, ioreq, sd, cap[4], AUDIO_HRL_SWITCH, FALSE, &mode, 1 ) )
		{
			if ( ( InitCancelled( usbbase, fn, ioreq->io_Error ) ) ||
				( ! HRLTransfer( usbbase, ioreq, sd, cap[4], AUDIO_HRL_SWITCH, TRUE, &mode, 1 ) ) )
			{
				return ( FALSE );
			}

			if ( mode == AUDIO_BRL_PROTOCOL )
			{
				return ( TRUE );
			}
		}
	}

	if ( ( mode != AUDIO_HRL_PROTOCOL ) ||
		( ! HRLReadContainer( usbbase, ioreq, sd, cap, header, sizeof( header ) ) ) )
	{
		return ( FALSE );
	}

	size = HRLWord( header );

	if ( ( size < sizeof( header ) + 8 ) || ( ! HRLContainerValid( header, cap, size ) ) )
	{
		return ( FALSE );
	}

	container = MEM_ALLOCIOBUFFER( size, FALSE );

	if ( ! container )
	{
		return ( FALSE );
	}

	result = ( HRLReadContainer( usbbase, ioreq, sd, cap, container, size ) ) &&
		( HRLContainerValid( container, cap, size ) ) &&
		( ! InitCancelled( usbbase, fn, ioreq->io_Error ) ) &&
		( HRLInstall( usbbase, fn, iad, base, base_end, container + sizeof( header ), container + size ) );

	MEM_FREEIOBUFFER( container );

	return ( result );
}

// --

SEC_CODE static S32
HRLBOSValid( struct USBBase *usbbase, const U8 *bos, const U8 *end, U8 configuration )
{
	const U8 *cap;
	U8 seen[256];
	U32 count;

	if ( ( end - bos < 5 ) || ( bos[0] != 5 ) || ( bos[1] != DSCTYPE_BOS ) ||
		( HRLWord( bos + 2 ) != (U32) ( end - bos ) ) || ( ! HRLDescriptorsValid( bos + 5, end ) ) )
	{
		return ( FALSE );
	}

	MEM_SET( seen, 0, sizeof( seen ) );

	count = 0;

	for( cap = bos + 5; cap < end; cap += cap[0] )
	{
		if ( ( cap[0] < 3 ) || ( cap[1] != DSCTYPE_Device_Capability ) )
		{
			return ( FALSE );
		}

		count++;

		if ( ( cap[0] == 11 ) && ( cap[2] == AUDIO_HRL_CAPABILITY ) &&
			( cap[3] == configuration ) && ( cap[6] == USBCLASS_Audio ) && ( cap[8] == AUDIO_HRL_PROTOCOL ) )
		{
			if ( seen[cap[4]] )
			{
				return ( FALSE );
			}

			seen[cap[4]] = TRUE;
		}
	}

	return ( count == bos[4] );
}

// --

SEC_CODE static S32
__Audio_HRL( struct USBBase *usbbase, struct RealFunctionNode *fn, struct USB2_IORequest *ioreq,
	struct USB2_SetupData *sd, S32 *selected )
{
	const U8 *config;
	const U8 *end;
	const U8 *iad;
	const U8 *base;
	const U8 *span;
	const U8 *cap;
	const U8 *bos_end;

	if ( fn->fkt_AudioHRLRetry )
	{
		return ( TRUE );
	}

	config = (PTR) fn->fkt_Config_Desc_Buf;
	end = config + fn->fkt_Config_Desc_Size;

	if ( ( end - config < 9 ) || ( config[0] < 9 ) || ( config[1] != DSCTYPE_Configuration ) ||
		( HRLWord( config + 2 ) != fn->fkt_Config_Desc_Size ) || ( ! config[5] ) ||
		( ! HRLDescriptorsValid( config, end ) ) )
	{
		return ( TRUE );
	}

	for( iad = config + config[0]; ( iad < end ) && ( ! HRLBaseAudio( iad ) ); iad += iad[0] )
	{
	}

	if ( iad == end )
	{
		return ( TRUE );
	}

	if ( ! fn->fkt_BOSDescriptor )
	{
		__Get_BOS( fn, ioreq, sd, usbbase );
	}

	if ( InitCancelled( usbbase, fn, ioreq->io_Error ) )
	{
		return ( FALSE );
	}

	if ( ! fn->fkt_BOSDescriptor )
	{
		return ( TRUE );
	}

	cap = fn->fkt_BOSDescriptor + 5;
	bos_end = fn->fkt_BOSDescriptor + fn->fkt_BOSSize;

	if ( ! HRLBOSValid( usbbase, fn->fkt_BOSDescriptor, bos_end, config[5] ) )
	{
		return ( TRUE );
	}

	for( ; cap < bos_end; cap += cap[0] )
	{
		if ( ( cap[0] != 11 ) || ( cap[1] != DSCTYPE_Device_Capability ) || ( cap[2] != AUDIO_HRL_CAPABILITY ) ||
			( cap[3] != config[5] ) || ( cap[6] != USBCLASS_Audio ) || ( cap[7] ) ||
			( cap[8] != AUDIO_HRL_PROTOCOL ) || ( ! HRLWord( cap + 9 ) ) )
		{
			continue;
		}

		// A previous Audio Function may have replaced the configuration buffer.
		for( iad = config + config[0]; iad < end; iad += iad[0] )
		{
			if ( ( HRLBaseAudio( iad ) ) && ( iad[2] == cap[4] ) && ( iad[3] == cap[5] ) )
			{
				break;
			}
		}

		if ( iad == end )
		{
			continue;
		}

		span = HRLBaseSpan( config, end, iad, &base );

		if ( ! span )
		{
			continue;
		}

		if ( ! *selected )
		{
			if ( ( ! USB2_Config_ReservePower( usbbase, fn, config[8] ) ) ||
				( ! USB2_Config_Select( usbbase, (PTR) ioreq, config[5] ) ) )
			{
				return ( FALSE );
			}

			*selected = TRUE;
		}

		if ( ! HRLSwitch( usbbase, fn, ioreq, sd, cap, iad, base, span ) )
		{
			fn->fkt_AudioHRLRetry = TRUE;

			USBERROR( "USB Audio : Unable to read a compatible UAC4 descriptor set on interface %lu", (U32) cap[4] );

			return ( FALSE );
		}

		config = (PTR) fn->fkt_Config_Desc_Buf;
		end = config + fn->fkt_Config_Desc_Size;
	}

	return ( TRUE );
}

// --
