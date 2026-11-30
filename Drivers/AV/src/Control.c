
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
AV_Control( struct USB2AVIFace *Self, const struct USB2_AVInfo *target, const struct USB2_AVCommand *command,
	const U8 *input, U32 size, U8 *output, U32 capacity, U32 *actual )
{
	static const struct AVRequest empty;

	struct AVRequest request;

	S32 result;

	if ( actual )
	{
		*actual = 0;
	}

	if ( ( ! target ) || ( ! command ) || ( ! command->Entity ) ||
		( command->Type < USB2_AV_SETR ) || ( command->Type > USB2_AV_GET ) ||
		( command->Property < USB2_AV_CURRENT ) || ( command->Property > USB2_AV_NEXT ) ||
		( size > USB2_AV_MAX_PAYLOAD ) || ( ( size ) && ( ! input ) ) || ( ( capacity ) && ( ! output ) ) )
	{
		return ( USB2_AV_BAD_ARGUMENT );
	}

	IExec->CopyMem( &empty, &request, sizeof( request ) );

	request.Command = *command;
	request.Input = input;
	request.Output = output;
	request.Size = size;
	request.Capacity = capacity;

	result = AV_Submit( Self, target, &request );

	if ( actual )
	{
		*actual = request.Actual;
	}

	return ( result );
}

// --
