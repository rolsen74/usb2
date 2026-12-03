
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/AV.h"

// --

S32
AV_Capture( struct USB2AVIFace *Self, const struct USB2_AVInfo *target,
	U32 interface, U32 alternate, U32 packets, U8 *output, U32 capacity, U32 *actual )
{
	static const struct AVRequest empty;

	struct AVRequest request;

	S32 result;

	if ( actual )
	{
		*actual = 0;
	}

	if ( ( ! target ) || ( interface > 255 ) || ( ! alternate ) || ( alternate > 255 ) ||
		( ! packets ) || ( packets > USB2_AV_MAX_CAPTURE_PACKETS ) || ( ! output ) || ( ! capacity ) )
	{
		return ( USB2_AV_BAD_ARGUMENT );
	}

	IExec->CopyMem( &empty, &request, sizeof( request ) );

	request.Operation = AV_CAPTURE;
	request.Direction = EPADR_Dir_In;
	request.StreamInterface = interface;
	request.Alternate = alternate;
	request.Packets = packets;
	request.Output = output;
	request.Capacity = capacity;

	result = AV_Submit( Self, target, &request );

	if ( actual )
	{
		*actual = request.Actual;
	}

	return ( result );
}

// --
S32
AV_StreamInfo( struct USB2AVIFace *Self, const struct USB2_AVInfo *target, U32 interface,
	U32 alternate, U32 direction, struct USB2_AVStreamInfo *info )
{
	static const struct AVRequest empty;
	static const struct USB2_AVStreamInfo blank;

	struct AVRequest request;

	if ( ( ! target ) || ( ! info ) || ( interface > 255 ) || ( ! alternate ) || ( alternate > 255 ) ||
		( ( direction != EPADR_Dir_In ) && ( direction != EPADR_Dir_Out ) ) )
	{
		return ( USB2_AV_BAD_ARGUMENT );
	}

	*info = blank;

	IExec->CopyMem( &empty, &request, sizeof( request ) );

	request.Operation = AV_STREAM_INFO;
	request.Direction = direction;
	request.Stream = info;
	request.StreamInterface = interface;
	request.Alternate = alternate;

	return ( AV_Submit( Self, target, &request ) );
}

// --

S32
AV_Playback( struct USB2AVIFace *Self, const struct USB2_AVInfo *target,
	U32 interface, U32 alternate, U32 packets, const U8 *input, U32 size, U32 *actual )
{
	static const struct AVRequest empty;

	struct AVRequest request;

	S32 result;

	if ( actual )
	{
		*actual = 0;
	}

	if ( ( ! target ) || ( interface > 255 ) || ( ! alternate ) || ( alternate > 255 ) ||
		( ! packets ) || ( packets > USB2_AV_MAX_CAPTURE_PACKETS ) || ( ! input ) || ( ! size ) )
	{
		return ( USB2_AV_BAD_ARGUMENT );
	}

	IExec->CopyMem( &empty, &request, sizeof( request ) );

	request.Operation = AV_PLAYBACK;
	request.Direction = EPADR_Dir_Out;
	request.Input = input;
	request.Size = size;
	request.StreamInterface = interface;
	request.Alternate = alternate;
	request.Packets = packets;

	result = AV_Submit( Self, target, &request );

	if ( actual )
	{
		*actual = request.Actual;
	}

	return ( result );
}

// --
S32
AV_CaptureMode( struct USB2AVIFace *Self, const struct USB2_AVInfo *target,
	U32 interface, U16 entity, U32 mode, U32 minimum, U32 packets, U8 *output, U32 capacity, U32 *actual )
{
	static const struct AVRequest empty;

	struct AVRequest request;

	S32 result;

	if ( actual )
	{
		*actual = 0;
	}

	if ( ( ! target ) || ( interface > 255 ) || ( ! entity ) || ( ! mode ) || ( ! minimum ) ||
		( ! packets ) || ( packets > USB2_AV_MAX_CAPTURE_PACKETS ) || ( ( capacity ) && ( ! output ) ) )
	{
		return ( USB2_AV_BAD_ARGUMENT );
	}

	IExec->CopyMem( &empty, &request, sizeof( request ) );

	request.Operation = AV_CAPTURE;
	request.Direction = EPADR_Dir_In;
	request.StreamInterface = interface;
	request.Entity = entity;
	request.Mode = mode;
	request.MinimumBytes = minimum;
	request.Packets = packets;
	request.Output = output;
	request.Capacity = capacity;

	result = AV_Submit( Self, target, &request );

	if ( actual )
	{
		*actual = request.Actual;
	}

	return ( result );
}

// --
