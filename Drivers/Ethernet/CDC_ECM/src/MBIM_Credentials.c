
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "All.h"
#include "MBIM.h"

#include <devices/usb2env.h>

// --

#define MBIM_AUTH_NONE 0U
#define MBIM_AUTH_PAP 1U
#define MBIM_AUTH_CHAP 2U
#define MBIM_AUTH_MSCHAPV2 3U
#define MBIM_AUTH_INVALID 0xffffffffU
#define MBIM_CREDENTIAL_MAX 255U

// --

void
MBIM_ClearSecret( void *data, U32 size )
{
	volatile U8 *bytes;

	bytes = data;

	while( size )
	{
		*bytes++ = 0;
		size--;
	}
}

// --

static U32
ReadAuth( void )
{
	char auth[16];
	LONG length;
	LONG error;

	length = IDOS->GetVar( USB2_ENV( "USB2-MBIM-Auth" ), auth, sizeof( auth ), GVF_GLOBAL_ONLY | GVF_BINARY_VAR );

	if ( length < 0 )
	{
		error = IDOS->IoErr();

		return ( ( ( error == ERROR_OBJECT_NOT_FOUND ) || ( error == ERROR_DIR_NOT_FOUND ) ) ?
			MBIM_AUTH_NONE : MBIM_AUTH_INVALID );
	}

	if ( ( (U32) length >= sizeof( auth ) ) || ( memchr( auth, 0, length ) ) )
	{
		return ( MBIM_AUTH_INVALID );
	}

	auth[length] = 0;

	if ( ! strcmp( auth, "None" ) )
	{
		return ( MBIM_AUTH_NONE );
	}

	if ( ! strcmp( auth, "PAP" ) )
	{
		return ( MBIM_AUTH_PAP );
	}

	if ( ! strcmp( auth, "CHAP" ) )
	{
		return ( MBIM_AUTH_CHAP );
	}

	if ( ! strcmp( auth, "MSCHAPv2" ) )
	{
		return ( MBIM_AUTH_MSCHAPV2 );
	}

	return ( MBIM_AUTH_INVALID );
}

// --

static S32
AppendCredential( const char *name, U8 *request, U32 capacity, U32 *size, U32 field )
{
	U8 value[MBIM_CREDENTIAL_MAX + 2];
	LONG length;
	U32 index;
	U32 padded;
	S32 valid;

	length = IDOS->GetVar( name, (char *) value, sizeof( value ), GVF_GLOBAL_ONLY | GVF_BINARY_VAR );
	valid = FALSE;

	if ( ( length > 0 ) && ( (U32) length <= MBIM_CREDENTIAL_MAX ) )
	{
		padded = ( 2 * length + 3 ) & ~3U;

		if ( ( *size <= capacity ) && ( padded <= capacity - *size ) )
		{
			for( index = 0; index < (U32) length; index++ )
			{
				if ( ( value[index] < 32 ) || ( value[index] > 126 ) )
				{
					break;
				}

				request[*size + 2 * index] = value[index];
			}

			if ( index == (U32) length )
			{
				CDC_Put32( request + field, *size );

				CDC_Put32( request + field + 4, length * 2 );

				*size += padded;
				valid = TRUE;
			}
		}
	}

	MBIM_ClearSecret( value, sizeof( value ) );

	return ( valid );
}

// --

S32
MBIM_EncodeCredentials( U8 *request, U32 capacity, U32 *size )
{
	U32 auth;

	auth = ReadAuth();

	if ( ( auth == MBIM_AUTH_INVALID ) || ( *size > capacity ) )
	{
		return ( FALSE );
	}

	if ( auth == MBIM_AUTH_NONE )
	{
		return ( TRUE );
	}

	if ( ( ! AppendCredential( USB2_ENV( "USB2-MBIM-User" ), request, capacity, size, 16 ) ) ||
		( ! AppendCredential( USB2_ENV( "USB2-MBIM-Password" ), request, capacity, size, 24 ) ) )
	{
		return ( FALSE );
	}

	CDC_Put32( request + 36, auth );

	return ( TRUE );
}

// --
