
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Tool.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

// --

#define AV_XML_DEPTH 64

struct AVXMLTag
{
	const U8 *Name;
	const U8 *Local;
	U32 Size;
	U32 Entity;
	U32 Modes;
};

// --

static S32
Equals( const U8 *text, U32 size, const char *name )
{
	return ( ( strlen( name ) == size ) && ( ! memcmp( text, name, size ) ) );
}

// --

static S32
IsName( U8 ch )
{
	return ( ( isalnum( ch ) ) || ( ch == '_' ) || ( ch == ':' ) || ( ch == '-' ) || ( ch == '.' ) );
}

// --

static const U8 *
SkipUntil( const U8 *p, const U8 *end, const char *token, U32 size )
{
	while ( (U32) ( end - p ) >= size )
	{
		if ( ! memcmp( p, token, size ) )
		{
			return ( p + size );
		}

		p++;
	}

	return ( NULL );
}

// --

static const U8 *
Attributes( struct AVXMLTag *tag, const U8 *p, const U8 *end )
{
	const U8 *name;
	const U8 *value;

	U8 quote;
	U32 id;
	U32 digits;

	while ( p < end )
	{
		while ( ( p < end ) && ( isspace( *p ) ) )
		{
			p++;
		}

		if ( ( p == end ) || ( *p == '/' ) || ( *p == '>' ) )
		{
			return ( p );
		}

		name = p;

		while ( ( p < end ) && ( IsName( *p ) ) )
		{
			p++;
		}

		if ( p == name )
		{
			return ( NULL );
		}

		digits = p - name;

		while ( ( p < end ) && ( isspace( *p ) ) )
		{
			p++;
		}

		if ( ( p == end ) || ( *p++ != '=' ) )
		{
			return ( NULL );
		}

		while ( ( p < end ) && ( isspace( *p ) ) )
		{
			p++;
		}

		if ( ( p == end ) || ( ( *p != '"' ) && ( *p != '\'' ) ) )
		{
			return ( NULL );
		}

		quote = *p++;
		value = p;

		while ( ( p < end ) && ( *p != quote ) && ( *p != '<' ) && ( *p ) )
		{
			p++;
		}

		if ( ( p == end ) || ( *p != quote ) )
		{
			return ( NULL );
		}

		if ( ( Equals( name, digits, "id" ) ) && ( p > value ) && ( p - value <= 5 ) )
		{
			id = 0;

			while ( ( value < p ) && ( isdigit( *value ) ) )
			{
				id = id * 10 + *value++ - '0';
			}

			if ( ( value == p ) && ( id <= 65535 ) )
			{
				tag->Entity = id;
			}
		}

		p++;
	}

	return ( NULL );
}

// --

static void
DescribeTag( struct AVXMLTag *stack, U32 depth )
{
	struct AVXMLTag *tag;
	struct AVXMLTag *owner;

	U32 size;
	U32 level;

	tag = &stack[depth];
	size = tag->Size - ( tag->Local - tag->Name );

	if ( tag->Entity )
	{
		printf( "Entity %u  %.*s\n", (unsigned) tag->Entity, (int) size, tag->Local );
	}

	if ( ( Equals( tag->Local, size, "videoBulkStreamConfig" ) ) ||
		( Equals( tag->Local, size, "videoIsoStreamConfig" ) ) || ( Equals( tag->Local, size, "audioStreamConfig" ) ) )
	{
		for ( level = depth; level; )
		{
			owner = &stack[--level];

			if ( owner->Entity )
			{
				owner->Modes++;

				printf( "  Entity %u mode %u  %.*s\n", (unsigned) owner->Entity,
					(unsigned) owner->Modes, (int) size, tag->Local );
				break;
			}
		}
	}
}

// --

S32
AV_InspectXml( const U8 *xml, U32 size )
{
	struct AVXMLTag stack[AV_XML_DEPTH];
	struct AVXMLTag *tag;

	const U8 *p;
	const U8 *end;
	const U8 *start;
	const U8 *local;
	U32 depth;
	U32 length;
	S32 root;
	S32 close;

	p = xml;
	end = xml + size;
	depth = 0;
	root = FALSE;

	if ( ( size >= 3 ) && ( ! memcmp( p, "\xef\xbb\xbf", 3 ) ) )
	{
		p += 3;
	}

	while ( p && p < end )
	{
		if ( *p != '<' )
		{
			if ( ( ! *p ) || ( ( ! depth ) && ( ! isspace( *p ) ) ) )
			{
				return ( FALSE );
			}

			p++;
			continue;
		}

		start = p++;

		if ( ( end - start >= 4 ) && ( ! memcmp( start, "<!--", 4 ) ) )
		{
			p = SkipUntil( start + 4, end, "-->", 3 );
			continue;
		}

		if ( ( end - start >= 2 ) && ( start[1] == '?' ) )
		{
			p = SkipUntil( start + 2, end, "?>", 2 );
			continue;
		}

		if ( ( depth ) && ( end - start >= 9 ) && ( ! memcmp( start, "<![CDATA[", 9 ) ) )
		{
			p = SkipUntil( start + 9, end, "]]>", 3 );
			continue;
		}

		close = ( p < end ) && ( *p == '/' );

		if ( close )
		{
			p++;
		}

		start = p;
		local = p;

		while ( ( p < end ) && ( IsName( *p ) ) )
		{
			if ( *p++ == ':' )
			{
				local = p;
			}
		}

		length = p - start;

		if ( ( ! length ) || ( p == end ) || ( p == local ) )
		{
			return ( FALSE );
		}

		if ( close )
		{
			if ( ! depth )
			{
				return ( FALSE );
			}

			tag = &stack[--depth];

			if ( ( tag->Size != length ) || ( memcmp( tag->Name, start, length ) ) )
			{
				return ( FALSE );
			}

			while ( ( p < end ) && ( isspace( *p ) ) )
			{
				p++;
			}

			if ( ( p == end ) || ( *p++ != '>' ) )
			{
				return ( FALSE );
			}

			continue;
		}

		if ( ! depth )
		{
			if ( ( root ) || ( ! Equals( local, p - local, "avConfiguration" ) ) )
			{
				return ( FALSE );
			}

			root = TRUE;
		}

		if ( depth == AV_XML_DEPTH )
		{
			return ( FALSE );
		}

		tag = &stack[depth];
		tag->Name = start;
		tag->Local = local;
		tag->Size = length;
		tag->Entity = 0;
		tag->Modes = 0;

		p = Attributes( tag, p, end );

		if ( ( ! p ) || ( p == end ) )
		{
			return ( FALSE );
		}

		DescribeTag( stack, depth );

		if ( *p == '/' )
		{
			p++;
		}
		else
		{
			depth++;
		}

		if ( ( p == end ) || ( *p++ != '>' ) )
		{
			return ( FALSE );
		}
	}

	return ( ( p ) && ( root ) && ( ! depth ) );
}

// --
