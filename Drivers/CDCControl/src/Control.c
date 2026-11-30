
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/CDC.h"

// --

S32
CDC_Control( struct USB2CDCIFace *Self, const struct USB2_CDCInfo *target,
	const struct USB2_CDCCommand *command, U8 *data, U32 length, U32 *actual )
{
	static const struct CDCRequest empty;

	struct CDCRequest request;

	S32 result;

	if ( actual )
	{
		*actual = 0;
	}

	if ( ( ! target ) || ( ! command ) || ( command->Reserved ) ||
		( length > USB2_CDC_MAX_TRANSFER ) || ( ( length ) && ( ! data ) ) )
	{
		return ( USB2_CDC_BAD_ARGUMENT );
	}

	IExec->CopyMem( &empty, &request, sizeof( request ) );

	request.Command = *command;
	request.Data = data;
	request.Length = length;

	result = CDC_Submit( Self, target, &request );

	if ( actual )
	{
		*actual = request.Actual;
	}

	return ( result );
}

// --
