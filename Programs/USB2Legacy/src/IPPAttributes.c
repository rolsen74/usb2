
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "IPP.h"

#include <strings.h>

// --

#define IPP_OPERATION_GROUP 0x01
#define IPP_JOB_GROUP 0x02
#define IPP_END_ATTRIBUTES 0x03
#define IPP_PRINTER_GROUP 0x04
#define IPP_UNSUPPORTED_GROUP 0x05
#define IPP_FIRST_EXTENSION_GROUP 0x06
#define IPP_TAG_UNKNOWN 0x12
#define IPP_TAG_NO_VALUE 0x13
#define IPP_TAG_INTEGER 0x21
#define IPP_TAG_BOOLEAN 0x22
#define IPP_TAG_OCTET_STRING 0x30
#define IPP_TAG_RESOLUTION 0x32
#define IPP_TAG_BEGIN_COLLECTION 0x34
#define IPP_TAG_LOCALIZED_TEXT 0x35
#define IPP_TAG_END_COLLECTION 0x37
#define IPP_TAG_TEXT 0x41
#define IPP_TAG_MEMBER_NAME 0x4a
#define IPP_MEDIA_DEPTH_MAX 16
#define IPP_TAG_EXTENSION 0x7f
#define IPP_STATUS_SUBSTITUTED 0x0001
#define IPP_STATUS_CONFLICTING 0x0002
#define IPP_STATUS_FORBIDDEN 0x0401
#define IPP_STATUS_NOT_AUTHENTICATED 0x0402
#define IPP_STATUS_NOT_AUTHORIZED 0x0403
#define IPP_STATUS_NOT_POSSIBLE 0x0404
#define IPP_STATUS_NOT_FOUND 0x0406
#define IPP_STATUS_GONE 0x0407
#define IPP_STATUS_FORMAT_NOT_SUPPORTED 0x040a
#define IPP_STATUS_OPERATION_NOT_SUPPORTED 0x0501
#define IPP_VALUE_UNKNOWN ( ~0U )

struct IPPAttribute
{
	const U8 *Name;
	const U8 *Value;
	U32 NameLength;
	U32 ValueLength;
	U8 Tag;
};

struct IPPValueList
{
	const U8 *Start;
	const U8 *End;
	U32 Count;
};

struct IPPSupply
{
	const U8 *Fields[4];
	U32 Lengths[4];
	S32 Level;
	S32 Capacity;
};

#define IPP_SUPPLY_ABSENT (-4)

static const char *const JobCounters[] =
{
	"job-impressions-completed",
	"job-media-sheets-completed",
	"job-k-octets-processed"
};

struct IPPJob
{
	const U8 *Reasons;
	const U8 *ReasonsEnd;
	const U8 *Name;
	U32 NameLength;
	U32 ID;
	U32 State;
	U32 Counters[sizeof( JobCounters ) / sizeof( *JobCounters )];
	U32 CounterMask;
};

struct IPPPrinter
{
	const U8 *MediaSupported;
	const U8 *MediaReadyName;
	const U8 *LoadedMediaName;
	struct IPPValueList MediaReady;
	struct IPPValueList LoadedMedia;
	const U8 *QualitySupported;
	const U8 *ResolutionSupported;
	const U8 *NumberUpSupported;
	const U8 *OrientationSupported;
	const U8 *OutputBinSupported;
	const U8 *FinishingsDefault;
	const U8 *FinishingsSupported;
	const U8 *Language;
	U32 LanguageLength;
	S32 MediaDefaultShown;
	S32 QualityDefaultShown;
	S32 ResolutionDefaultShown;
	S32 ColorModeDefaultShown;
	S32 NumberUpDefaultShown;
	S32 OrientationDefaultShown;
	S32 OutputBinDefaultShown;
	S32 PriorityDefault;
	S32 PrioritySupported;
};

enum IPPMediaMember
{
	IPP_MEDIA_UNKNOWN,
	IPP_MEDIA_ROOT,
	IPP_MEDIA_SIZE,
	IPP_MEDIA_SIZE_NAME,
	IPP_MEDIA_SOURCE,
	IPP_MEDIA_TYPE,
	IPP_MEDIA_X,
	IPP_MEDIA_Y
};

struct IPPMediaDimension
{
	U32 Lower;
	U32 Upper;
	S32 Present;
};

struct IPPLoadedMedia
{
	struct IPPAttribute SizeName;
	struct IPPAttribute Source;
	struct IPPAttribute Type;
	struct IPPMediaDimension X;
	struct IPPMediaDimension Y;
};

static const char * const QualityNames[] = { "draft", "normal", "high" };

// --

static U32
Integer( const U8 *data )
{
	return ( ( (U32) data[0] << 24 ) | ( (U32) data[1] << 16 ) | ( (U32) data[2] << 8 ) | data[3] );
}

// --

static const U8 *
Attribute( const U8 *data, const U8 *limit, struct IPPAttribute *attribute )
{
	attribute->Tag = *data++;

	if ( limit - data < 4 )
	{
		return ( NULL );
	}

	attribute->NameLength = ( (U32) data[0] << 8 ) | data[1];
	data += 2;

	// IPP encodes both lengths as nonnegative signed shorts.
	if ( ( attribute->NameLength > 0x7fff ) || ( attribute->NameLength > (U32) ( limit - data - 2 ) ) )
	{
		return ( NULL );
	}

	attribute->Name = data;
	data += attribute->NameLength;
	attribute->ValueLength = ( (U32) data[0] << 8 ) | data[1];
	data += 2;

	if ( ( attribute->ValueLength > 0x7fff ) || ( attribute->ValueLength > (U32) ( limit - data ) ) ||
		( ( attribute->Tag == IPP_TAG_EXTENSION ) && ( attribute->ValueLength < 4 ) ) )
	{
		return ( NULL );
	}

	attribute->Value = data;

	return ( data + attribute->ValueLength );
}

// --

static void
PrintText( const U8 *text, U32 length )
{
	U32 idx;

	for ( idx = 0; idx < length; idx++ )
	{
		putchar( ( text[idx] >= 32 ) && ( text[idx] != 127 ) ? text[idx] : '?' );
	}
}

// --

static S32
Named( const U8 *name, U32 length, const char *expected )
{
	return ( ( length == strlen( expected ) ) && ( ! memcmp( name, expected, length ) ) );
}

// --

static S32
SupplyNumber( const U8 *value, const U8 *end, S32 *number )
{
	U32 magnitude;
	U32 digit;
	S32 negative;

	magnitude = 0;
	negative = *value == '-';
	value += negative;

	if ( value == end )
	{
		return ( FALSE );
	}

	while( value < end )
	{
		digit = *value++ - '0';

		if ( ( digit > 9 ) || ( magnitude > ( 0x7fffffffU - digit ) / 10 ) )
		{
			return ( FALSE );
		}

		magnitude = magnitude * 10 + digit;
	}

	if ( ( negative ) && ( ( ! magnitude ) || ( magnitude > 3 ) ) )
	{
		return ( FALSE );
	}

	*number = negative ? -(S32) magnitude : (S32) magnitude;

	return ( TRUE );
}

// --

static S32
SupplyKey( const U8 *name, U32 length, const char *expected )
{
	return ( ( length == strlen( expected ) ) && ( ! strncasecmp( (const char *) name, expected, length ) ) );
}

// --

static S32
ReadSupply( const struct IPPAttribute *attribute, struct IPPSupply *supply )
{
	static const char *const keys[] = { "type", "colorantname", "unit", "class" };

	const U8 *key;
	const U8 *value;
	const U8 *end;
	const U8 *separator;
	const U8 *cursor;
	U32 key_length;
	U32 idx;

	if ( ( attribute->Tag != IPP_TAG_OCTET_STRING ) || ( ! attribute->ValueLength ) ||
		( attribute->ValueLength > 1023 ) )
	{
		return ( FALSE );
	}

	memset( supply, 0, sizeof( *supply ) );

	supply->Level = IPP_SUPPLY_ABSENT;
	supply->Capacity = IPP_SUPPLY_ABSENT;
	key = attribute->Value;
	end = key + attribute->ValueLength;

	while( key < end )
	{
		separator = memchr( key, ';', end - key );

		if ( ! separator )
		{
			return ( FALSE );
		}

		value = memchr( key, '=', separator - key );

		if ( ( ! value ) || ( value == key ) || ( value + 1 == separator ) )
		{
			return ( FALSE );
		}

		key_length = value++ - key;

		for ( cursor = key; cursor < value - 1; cursor++ )
		{
			if ( ( ( *cursor < 'A' ) || ( *cursor > 'Z' ) ) &&
				( ( *cursor < 'a' ) || ( *cursor > 'z' ) ) &&
				( ( *cursor < '0' ) || ( *cursor > '9' ) ) && ( *cursor != '-' ) )
			{
				return ( FALSE );
			}
		}

		for ( cursor = value; cursor < separator; cursor++ )
		{
			if ( ( ( *cursor < 'A' ) || ( *cursor > 'Z' ) ) &&
				( ( *cursor < 'a' ) || ( *cursor > 'z' ) ) &&
				( ( *cursor < '0' ) || ( *cursor > '9' ) ) && ( *cursor != '-' ) &&
				( *cursor != '_' ) && ( *cursor != '.' ) && ( *cursor != ',' ) )
			{
				return ( FALSE );
			}
		}

		if ( SupplyKey( key, key_length, "level" ) )
		{
			if ( ( supply->Level != IPP_SUPPLY_ABSENT ) || ( ! SupplyNumber( value, separator, &supply->Level ) ) )
			{
				return ( FALSE );
			}
		}
		else if ( SupplyKey( key, key_length, "maxcapacity" ) )
		{
			if ( ( supply->Capacity != IPP_SUPPLY_ABSENT ) ||
				( ! SupplyNumber( value, separator, &supply->Capacity ) ) || ( supply->Capacity < -2 ) )
			{
				return ( FALSE );
			}
		}
		else
		{
			for ( idx = 0; idx < sizeof( keys ) / sizeof( *keys ); idx++ )
			{
				if ( SupplyKey( key, key_length, keys[idx] ) )
				{
					if ( supply->Fields[idx] )
					{
						return ( FALSE );
					}

					supply->Fields[idx] = value;
					supply->Lengths[idx] = separator - value;

					break;
				}
			}
		}

		key = separator + 1;
	}

	return ( TRUE );
}

// --

static S32
ReadLocalizedValue( struct IPPAttribute *attribute, U32 maximum )
{
	const U8 *value;
	U32 language;
	U32 length;
	U32 idx;
	U8 byte;

	if ( attribute->ValueLength < 4 )
	{
		return ( FALSE );
	}

	value = attribute->Value;
	language = ( (U32) value[0] << 8 ) | value[1];

	if ( ( ! language ) || ( language > 63 ) || ( language > attribute->ValueLength - 4 ) )
	{
		return ( FALSE );
	}

	for ( idx = 0; idx < language; idx++ )
	{
		byte = value[2 + idx];

		if ( ( ( byte < 'A' ) || ( byte > 'Z' ) ) && ( ( byte < 'a' ) || ( byte > 'z' ) ) &&
			( ( byte < '0' ) || ( byte > '9' ) ) && ( byte != '-' ) )
		{
			return ( FALSE );
		}
	}

	value += 2 + language;
	length = ( (U32) value[0] << 8 ) | value[1];

	if ( ( length > maximum ) || ( length != attribute->ValueLength - 4 - language ) )
	{
		return ( FALSE );
	}

	attribute->Value = value + 2;
	attribute->ValueLength = length;

	return ( TRUE );
}

// --

static S32
ReadSupplyDescription( struct IPPAttribute *attribute )
{
	if ( attribute->Tag == IPP_TAG_TEXT )
	{
		return ( attribute->ValueLength <= 1023 );
	}

	return ( ( attribute->Tag == IPP_TAG_LOCALIZED_TEXT ) && ( ReadLocalizedValue( attribute, 1023 ) ) );
}

// --

static S32
RecordSupply( struct IPPValueList *list, struct IPPAttribute attribute, const U8 *start, const U8 *end, S32 description )
{
	struct IPPSupply supply;

	if ( ( attribute.NameLength ) ? ( list->Start != NULL ) : ( ( ! list->Count ) || ( list->End != start ) ) )
	{
		return ( FALSE );
	}

	if ( ( attribute.Tag == IPP_TAG_UNKNOWN ) || ( attribute.Tag == IPP_TAG_NO_VALUE ) )
	{
		list->Start = start;

		return ( ( attribute.NameLength ) && ( ! attribute.ValueLength ) );
	}

	if ( description ? ( ! ReadSupplyDescription( &attribute ) ) : ( ! ReadSupply( &attribute, &supply ) ) )
	{
		return ( FALSE );
	}

	if ( attribute.NameLength )
	{
		list->Start = start;
	}

	list->End = end;
	list->Count++;

	return ( TRUE );
}

// --

static void
PrintSupplyNumber( const char *label, S32 number )
{
	static const char *const special[] = { "unreported", "some remaining", "unknown", "other" };

	if ( number >= 0 )
	{
		printf( ", %s %d", label, (int) number );
	}
	else
	{
		printf( ", %s %s", label, special[number - IPP_SUPPLY_ABSENT] );
	}
}

// --

static void
ShowSupplies( const struct IPPValueList *supplies, const struct IPPValueList *descriptions )
{
	static const char *const labels[] = { "type", "color", "unit", "class" };

	struct IPPAttribute attribute;
	struct IPPSupply supply;

	const U8 *record;
	const U8 *description;
	U32 idx;
	U32 field;

	if ( ! supplies->Count )
	{
		puts( "Printer supply information unavailable." );

		return;
	}

	record = supplies->Start;
	description = supplies->Count == descriptions->Count ? descriptions->Start : NULL;

	for ( idx = 0; idx < supplies->Count; idx++ )
	{
		record = Attribute( record, supplies->End, &attribute );

		ReadSupply( &attribute, &supply );

		printf( "Supply %u", (unsigned) idx + 1 );

		if ( description )
		{
			description = Attribute( description, descriptions->End, &attribute );

			ReadSupplyDescription( &attribute );

			fputs( " ", stdout );

			for ( field = 0; field < attribute.ValueLength; field++ )
			{
				if ( ( attribute.Value[field] >= 0x20 ) && ( attribute.Value[field] <= 0x7e ) &&
					( attribute.Value[field] != '\\' ) )
				{
					putchar( attribute.Value[field] );
				}
				else
				{
					printf( "\\x%02X", (unsigned) attribute.Value[field] );
				}
			}
		}

		for ( field = 0; field < sizeof( labels ) / sizeof( *labels ); field++ )
		{
			if ( supply.Fields[field] )
			{
				printf( ", %s ", labels[field] );

				PrintText( supply.Fields[field], supply.Lengths[field] );
			}
		}

		PrintSupplyNumber( "level", supply.Level );

		PrintSupplyNumber( "capacity", supply.Capacity );

		putchar( '\n' );
	}
}

// --

S32
IPP_Keyword( const U8 *text, size_t length )
{
	U32 idx;
	U8 byte;

	if ( ( ! length ) || ( length > IPP_KEYWORD_MAX ) || ( text[0] < 'a' ) || ( text[0] > 'z' ) )
	{
		return ( FALSE );
	}

	for ( idx = 1; idx < length; idx++ )
	{
		byte = text[idx];

		if ( ! ( ( ( byte >= 'a' ) && ( byte <= 'z' ) ) || ( ( byte >= '0' ) && ( byte <= '9' ) ) ||
			( byte == '-' ) || ( byte == '.' ) || ( byte == '_' ) ) )
		{
			return ( FALSE );
		}
	}

	return ( TRUE );
}

// --

static void
RecordJobCounter( struct IPPJob *job, const struct IPPAttribute *attribute, S32 unknown )
{
	U32 idx;
	U32 value;

	if ( ! attribute->NameLength )
	{
		return;
	}

	for ( idx = 0; idx < sizeof( JobCounters ) / sizeof( *JobCounters ); idx++ )
	{
		if ( ( job->CounterMask & ( 1U << idx ) ) || ( ! Named( attribute->Name, attribute->NameLength, JobCounters[idx] ) ) )
		{
			continue;
		}

		if ( unknown )
		{
			value = IPP_VALUE_UNKNOWN;
		}
		else if ( ( attribute->Tag == IPP_TAG_INTEGER ) && ( attribute->ValueLength == 4 ) )
		{
			value = Integer( attribute->Value );

			if ( value > 0x7fffffffU )
			{
				return;
			}
		}
		else
		{
			return;
		}

		job->Counters[idx] = value;
		job->CounterMask |= 1U << idx;

		return;
	}
}

// --

S32
IPP_ValidJobName( const U8 *text, size_t length )
{
	U32 scalar;
	U32 minimum;
	U32 count;
	U8 byte;

	if ( length > IPP_JOB_NAME_MAX )
	{
		return ( FALSE );
	}

	while ( length )
	{
		byte = *text++;
		length--;

		if ( byte < 0x80 )
		{
			continue;
		}

		if ( ( byte >= 0xc2 ) && ( byte <= 0xdf ) )
		{
			count = 1;
			scalar = byte & 0x1f;
			minimum = 0x80;
		}
		else if ( ( byte >= 0xe0 ) && ( byte <= 0xef ) )
		{
			count = 2;
			scalar = byte & 0x0f;
			minimum = 0x800;
		}
		else if ( ( byte >= 0xf0 ) && ( byte <= 0xf4 ) )
		{
			count = 3;
			scalar = byte & 7;
			minimum = 0x10000;
		}
		else
		{
			return ( FALSE );
		}

		if ( count > length )
		{
			return ( FALSE );
		}

		length -= count;

		while ( count-- )
		{
			byte = *text++;

			if ( ( byte & 0xc0 ) != 0x80 )
			{
				return ( FALSE );
			}

			scalar = ( scalar << 6 ) | ( byte & 0x3f );
		}

		if ( ( scalar < minimum ) || ( scalar > 0x10ffff ) || ( ( scalar >= 0xd800 ) && ( scalar <= 0xdfff ) ) )
		{
			return ( FALSE );
		}
	}

	return ( TRUE );
}

// --

static S32
RecordJobName( struct IPPJob *job, const struct IPPAttribute *attribute )
{
	struct IPPAttribute name;

	if ( ( ! attribute->NameLength ) || ( job->Name ) )
	{
		return ( FALSE );
	}

	name = *attribute;

	if ( name.Tag == IPP_TAG_LOCALIZED_NAME )
	{
		if ( ! ReadLocalizedValue( &name, IPP_JOB_NAME_MAX ) )
		{
			return ( FALSE );
		}
	}
	else if ( ( name.Tag != IPP_TAG_NAME ) &&
		( ( name.ValueLength ) || ( ( name.Tag != IPP_TAG_UNKNOWN ) && ( name.Tag != IPP_TAG_NO_VALUE ) ) ) )
	{
		return ( FALSE );
	}

	if ( ! IPP_ValidJobName( name.Value, name.ValueLength ) )
	{
		return ( FALSE );
	}

	job->Name = name.Value;
	job->NameLength = ( ( name.Tag == IPP_TAG_UNKNOWN ) || ( name.Tag == IPP_TAG_NO_VALUE ) ) ?
		IPP_VALUE_UNKNOWN : name.ValueLength;

	return ( TRUE );
}

// --

static S32
RecordJob( struct IPPJob *job, const struct IPPAttribute *attribute, const U8 *name,
	U32 name_length, const U8 *start, const U8 *end, S32 progress )
{
	U32 value;
	S32 unknown;

	unknown = ( attribute->Tag == IPP_TAG_UNKNOWN ) && ( ! attribute->ValueLength );

	if ( Named( name, name_length, "job-id" ) )
	{
		if ( ( ! attribute->NameLength ) || ( job->ID ) )
		{
			return ( FALSE );
		}

		if ( unknown )
		{
			job->ID = IPP_VALUE_UNKNOWN;

			return ( TRUE );
		}

		if ( ( attribute->Tag != IPP_TAG_INTEGER ) || ( attribute->ValueLength != 4 ) )
		{
			return ( FALSE );
		}

		value = Integer( attribute->Value );

		if ( ( ! value ) || ( value > IPP_JOB_ID_MAX ) )
		{
			return ( FALSE );
		}

		job->ID = value;
	}
	else if ( Named( name, name_length, "job-state" ) )
	{
		if ( ( ! attribute->NameLength ) || ( job->State ) )
		{
			return ( FALSE );
		}

		if ( unknown )
		{
			job->State = IPP_VALUE_UNKNOWN;

			return ( TRUE );
		}

		if ( ( attribute->Tag != IPP_TAG_ENUM ) || ( attribute->ValueLength != 4 ) )
		{
			return ( FALSE );
		}

		value = Integer( attribute->Value );

		if ( ( value < 3 ) || ( value > IPP_JOB_ID_MAX ) )
		{
			return ( FALSE );
		}

		job->State = value;
	}
	else if ( Named( name, name_length, "job-state-reasons" ) )
	{
		if ( attribute->NameLength )
		{
			if ( job->Reasons )
			{
				return ( FALSE );
			}
		}
		else if ( ( ! job->Reasons ) || ( job->ReasonsEnd != start ) || ( *job->Reasons == IPP_TAG_UNKNOWN ) || ( unknown ) )
		{
			return ( FALSE );
		}

		if ( ( ! unknown ) &&
			( ( attribute->Tag != IPP_TAG_KEYWORD ) || ( ! IPP_Keyword( attribute->Value, attribute->ValueLength ) ) ) )
		{
			return ( FALSE );
		}

		if ( attribute->NameLength )
		{
			job->Reasons = start;
		}

		job->ReasonsEnd = end;
	}
	else if ( ( progress ) && ( Named( name, name_length, "job-name" ) ) )
	{
		return ( RecordJobName( job, attribute ) );
	}
	else if ( progress )
	{
		RecordJobCounter( job, attribute, unknown );
	}

	return ( TRUE );
}

// --

static void
ShowJob( const struct IPPJob *job )
{
	struct IPPAttribute attribute;

	static const char *const states[] =
	{
		"pending", "pending-held", "processing", "processing-stopped",
		"canceled", "aborted", "completed"
	};

	const U8 *cursor;
	U32 idx;

	if ( job->NameLength == IPP_VALUE_UNKNOWN )
	{
		puts( "job-name unavailable" );
	}
	else if ( job->Name )
	{
		fputs( "job-name ", stdout );

		for ( idx = 0; idx < job->NameLength; idx++ )
		{
			if ( ( job->Name[idx] < 32 ) || ( job->Name[idx] > 126 ) || ( job->Name[idx] == '\\' ) )
			{
				printf( "\\x%02X", (unsigned) job->Name[idx] );
			}
			else
			{
				putchar( job->Name[idx] );
			}
		}

		putchar( '\n' );
	}

	if ( ( job->State >= 3 ) && ( job->State <= 9 ) )
	{
		printf( "job-state %s\n", states[job->State - 3] );
	}
	else if ( job->State == IPP_VALUE_UNKNOWN )
	{
		puts( "job-state unknown" );
	}
	else if ( job->State )
	{
		printf( "job-state %u\n", (unsigned) job->State );
	}

	cursor = job->Reasons;

	while ( ( cursor ) && ( cursor != job->ReasonsEnd ) )
	{
		cursor = Attribute( cursor, job->ReasonsEnd, &attribute );

		if ( cursor )
		{
			if ( attribute.Tag == IPP_TAG_UNKNOWN )
			{
				puts( "job-state-reasons unknown" );

				break;
			}

			fputs( "job-state-reasons ", stdout );

			PrintText( attribute.Value, attribute.ValueLength );

			putchar( '\n' );
		}
	}

	for ( idx = 0; idx < sizeof( JobCounters ) / sizeof( *JobCounters ); idx++ )
	{
		if ( job->CounterMask & ( 1U << idx ) )
		{
			if ( job->Counters[idx] == IPP_VALUE_UNKNOWN )
			{
				printf( "%s unknown\n", JobCounters[idx] );
			}
			else
			{
				printf( "%s %u\n", JobCounters[idx], (unsigned) job->Counters[idx] );
			}
		}
	}
}

// --

static S32
ShowMedia( const struct IPPAttribute *attribute, const U8 *name, U32 length, S32 default_media )
{
	const U8 *value;
	U32 size;
	U32 language;

	value = attribute->Value;
	size = attribute->ValueLength;

	switch ( attribute->Tag )
	{
		case IPP_TAG_NO_VALUE:
		{
			if ( ( ! default_media ) || ( size ) )
			{
				return ( FALSE );
			}

			puts( "media-default no-value" );

			return ( TRUE );
		}

		case IPP_TAG_KEYWORD:
		{
			if ( ! IPP_Keyword( value, size ) )
			{
				return ( FALSE );
			}

			break;
		}

		case IPP_TAG_LOCALIZED_NAME:
		{
			if ( size < 4 )
			{
				return ( FALSE );
			}

			language = ( (U32) value[0] << 8 ) | value[1];

			if ( ( ! language ) || ( language > 63 ) || ( language > size - 4 ) )
			{
				return ( FALSE );
			}

			value += 2 + language;
			size -= 4 + language;

			if ( size != ( ( (U32) value[0] << 8 ) | value[1] ) )
			{
				return ( FALSE );
			}

			value += 2;
			break;
		}

		case IPP_TAG_NAME:
		{
			break;
		}

		default:
		{
			return ( FALSE );
		}
	}

	if ( size > 255 )
	{
		return ( FALSE );
	}

	PrintText( name, length );

	putchar( ' ' );

	PrintText( value, size );

	putchar( '\n' );

	return ( TRUE );
}

// --

static enum IPPMediaMember
MediaMember( const struct IPPAttribute *attribute, enum IPPMediaMember scope )
{
	const U8 *name;
	U32 length;

	name = attribute->Value;
	length = attribute->ValueLength;

	if ( scope == IPP_MEDIA_ROOT )
	{
		if ( Named( name, length, "media-size" ) )
		{
			return ( IPP_MEDIA_SIZE );
		}

		if ( Named( name, length, "media-size-name" ) )
		{
			return ( IPP_MEDIA_SIZE_NAME );
		}

		if ( Named( name, length, "media-source" ) )
		{
			return ( IPP_MEDIA_SOURCE );
		}

		if ( Named( name, length, "media-type" ) )
		{
			return ( IPP_MEDIA_TYPE );
		}
	}
	else if ( scope == IPP_MEDIA_SIZE )
	{
		if ( Named( name, length, "x-dimension" ) )
		{
			return ( IPP_MEDIA_X );
		}

		if ( Named( name, length, "y-dimension" ) )
		{
			return ( IPP_MEDIA_Y );
		}
	}

	return ( IPP_MEDIA_UNKNOWN );
}

// --

static void
RecordMediaName( struct IPPAttribute *field, struct IPPAttribute value )
{
	if ( ( field->Value ) || ( ! value.ValueLength ) )
	{
		return;
	}

	switch ( value.Tag )
	{
		case IPP_TAG_KEYWORD:
			if ( ! IPP_Keyword( value.Value, value.ValueLength ) )
			{
				return;
			}
			break;

		case IPP_TAG_LOCALIZED_NAME:
			if ( ! ReadLocalizedValue( &value, 255 ) )
			{
				return;
			}
			break;

		case IPP_TAG_NAME:
			break;

		default:
			return;
	}

	if ( ( value.ValueLength ) && ( IPP_ValidJobName( value.Value, value.ValueLength ) ) )
	{
		*field = value;
	}
}

// --

static void
RecordMediaDimension( struct IPPMediaDimension *dimension, const struct IPPAttribute *attribute, U32 minimum )
{
	U32 lower;
	U32 upper;

	if ( dimension->Present )
	{
		return;
	}

	if ( ( attribute->Tag == IPP_TAG_INTEGER ) && ( attribute->ValueLength == 4 ) )
	{
		lower = Integer( attribute->Value );
		upper = lower;
	}
	else if ( ( attribute->Tag == IPP_TAG_RANGE ) && ( attribute->ValueLength == 8 ) )
	{
		minimum = 1;

		lower = Integer( attribute->Value );

		upper = Integer( attribute->Value + 4 );
	}
	else
	{
		return;
	}

	if ( ( lower >= minimum ) && ( lower <= upper ) && ( upper <= 0x7fffffffU ) )
	{
		dimension->Lower = lower;
		dimension->Upper = upper;
		dimension->Present = TRUE;
	}
}

// --

static const U8 *
LoadedMedia( const U8 *data, const U8 *limit, struct IPPLoadedMedia *media, enum IPPMediaMember scope, U32 depth )
{
	struct IPPAttribute attribute;
	enum IPPMediaMember member;

	U32 seen;
	S32 haveMember;
	S32 needValue;

	if ( depth == IPP_MEDIA_DEPTH_MAX )
	{
		return ( NULL );
	}

	member = IPP_MEDIA_UNKNOWN;
	seen = 0;
	haveMember = FALSE;
	needValue = FALSE;

	while ( ( data < limit ) && ( *data >= 0x10 ) )
	{
		data = Attribute( data, limit, &attribute );

		if ( ( ! data ) || ( attribute.NameLength ) )
		{
			return ( NULL );
		}

		if ( attribute.Tag == IPP_TAG_END_COLLECTION )
		{
			return ( ( ! attribute.ValueLength && ! needValue ) ? data : NULL );
		}

		if ( attribute.Tag == IPP_TAG_MEMBER_NAME )
		{
			if ( ( needValue ) || ( ( ! attribute.ValueLength ) && ( ! haveMember ) ) ||
				( ( attribute.ValueLength ) && ( ! IPP_Keyword( attribute.Value, attribute.ValueLength ) ) ) )
			{
				return ( NULL );
			}

			member = attribute.ValueLength ? MediaMember( &attribute, scope ) : IPP_MEDIA_UNKNOWN;

			if ( member != IPP_MEDIA_UNKNOWN )
			{
				if ( seen & ( 1U << member ) )
				{
					return ( NULL );
				}

				seen |= 1U << member;
			}

			haveMember = TRUE;
			needValue = TRUE;

			continue;
		}

		if ( ! haveMember )
		{
			return ( NULL );
		}

		needValue = FALSE;

		if ( attribute.Tag == IPP_TAG_BEGIN_COLLECTION )
		{
			if ( attribute.ValueLength )
			{
				return ( NULL );
			}

			data = LoadedMedia( data, limit, media,
				member == IPP_MEDIA_SIZE ? IPP_MEDIA_SIZE : IPP_MEDIA_UNKNOWN, depth + 1 );

			if ( ! data )
			{
				return ( NULL );
			}
		}
		else
		{
			switch ( member )
			{
				case IPP_MEDIA_SIZE_NAME: RecordMediaName( &media->SizeName, attribute ); break;
				case IPP_MEDIA_SOURCE: RecordMediaName( &media->Source, attribute ); break;
				case IPP_MEDIA_TYPE: RecordMediaName( &media->Type, attribute ); break;
				case IPP_MEDIA_X: RecordMediaDimension( &media->X, &attribute, 1 ); break;
				case IPP_MEDIA_Y: RecordMediaDimension( &media->Y, &attribute, 0 ); break;
				default: break;
			}
		}

		// Read one value per recognized single-valued media member.
		member = IPP_MEDIA_UNKNOWN;
	}

	return ( NULL );
}

// --

static void
ShowMediaName( const char *label, const struct IPPAttribute *value )
{
	U32 index;
	U8 byte;

	if ( ! value->Value )
	{
		return;
	}

	printf( " %s=", label );

	for ( index = 0 ; index < value->ValueLength ; index++ )
	{
		byte = value->Value[index];

		if ( ( byte <= ' ' ) || ( byte >= 127 ) || ( byte == '\\' ) )
		{
			printf( "\\x%02X", (unsigned) byte );
		}
		else
		{
			putchar( byte );
		}
	}
}

// --

static void
ShowDimension( const struct IPPMediaDimension *dimension )
{
	printf( "%u.%02u", (unsigned) ( dimension->Lower / 100 ), (unsigned) ( dimension->Lower % 100 ) );

	if ( dimension->Upper != dimension->Lower )
	{
		printf( "-%u.%02u", (unsigned) ( dimension->Upper / 100 ), (unsigned) ( dimension->Upper % 100 ) );
	}
}

// --

static void
ShowLoadedMedia( const struct IPPPrinter *printer )
{
	struct IPPLoadedMedia media;
	struct IPPAttribute attribute;

	const U8 *data;
	U32 depth;
	S32 haveSize;
	S32 missingSize;

	data = printer->LoadedMedia.Start;
	haveSize = FALSE;
	missingSize = FALSE;

	while ( ( data ) && ( data < printer->LoadedMedia.End ) )
	{
		data = Attribute( data, printer->LoadedMedia.End, &attribute );

		if ( ( ! data ) || ( attribute.Tag != IPP_TAG_BEGIN_COLLECTION ) )
		{
			continue;
		}

		memset( &media, 0, sizeof( media ) );

		data = LoadedMedia( data, printer->LoadedMedia.End, &media, IPP_MEDIA_ROOT, 0 );

		if ( ! data )
		{
			break;
		}

		missingSize |= ( ! media.SizeName.Value ) && ( ! ( media.X.Present && media.Y.Present ) );

		if ( ( ! media.SizeName.Value ) && ( ! ( media.X.Present && media.Y.Present ) ) &&
			( ! media.Source.Value ) && ( ! media.Type.Value ) )
		{
			continue;
		}

		fputs( "media-col-ready", stdout );

		if ( media.SizeName.Value )
		{
			ShowMediaName( "size", &media.SizeName );

			haveSize = TRUE;
		}
		else if ( ( media.X.Present ) && ( media.Y.Present ) )
		{
			fputs( " size=", stdout );

			ShowDimension( &media.X );

			if ( media.Y.Upper )
			{
				putchar( 'x' );

				ShowDimension( &media.Y );

				fputs( " mm", stdout );
			}
			else
			{
				fputs( " mm wide, length unknown", stdout );
			}

			haveSize = TRUE;
		}

		ShowMediaName( "source", &media.Source );

		ShowMediaName( "type", &media.Type );

		putchar( '\n' );
	}

	if ( ( ! haveSize ) || ( missingSize ) )
	{
		data = printer->MediaReady.Start;
		depth = 0;

		while ( ( data ) && ( data < printer->MediaReady.End ) )
		{
			data = Attribute( data, printer->MediaReady.End, &attribute );

			if ( ! data )
			{
				break;
			}

			if ( attribute.Tag == IPP_TAG_BEGIN_COLLECTION )
			{
				depth++;
			}
			else if ( attribute.Tag == IPP_TAG_END_COLLECTION )
			{
				depth--;
			}
			else if ( ! depth )
			{
				ShowMedia( &attribute, (const U8 *) "media-ready", sizeof( "media-ready" ) - 1, FALSE );
			}
		}
	}
}

// --

static S32
RecordLoadedMedia( struct IPPPrinter *printer, struct IPPAttribute *attribute, const U8 *name,
	U32 length, const U8 *start, const U8 **data, const U8 *limit )
{
	struct IPPLoadedMedia media;

	if ( attribute->Tag == IPP_TAG_MEMBER_NAME )
	{
		return ( FALSE );
	}

	if ( Named( name, length, "media-ready" ) )
	{
		if ( ! printer->MediaReadyName )
		{
			printer->MediaReadyName = name;
		}

		if ( name == printer->MediaReadyName )
		{
			if ( ! printer->MediaReady.Start )
			{
				printer->MediaReady.Start = start;
			}

			printer->MediaReady.End = *data;
		}

		return ( TRUE );
	}

	if ( ! printer->LoadedMediaName )
	{
		printer->LoadedMediaName = name;
	}

	if ( attribute->Tag == IPP_TAG_BEGIN_COLLECTION )
	{
		if ( attribute->ValueLength )
		{
			return ( FALSE );
		}

		memset( &media, 0, sizeof( media ) );

		*data = LoadedMedia( *data, limit, &media, IPP_MEDIA_ROOT, 0 );

		if ( ! *data )
		{
			return ( FALSE );
		}

		if ( name == printer->LoadedMediaName )
		{
			if ( ! printer->LoadedMedia.Start )
			{
				printer->LoadedMedia.Start = start;
			}

			printer->LoadedMedia.End = *data;
		}
	}

	return ( TRUE );
}

// --

static S32
ShowQuality( const struct IPPAttribute *attribute, const U8 *name, U32 length )
{
	U32 quality;

	if ( ( attribute->Tag != IPP_TAG_ENUM ) || ( attribute->ValueLength != 4 ) )
	{
		return ( FALSE );
	}

	quality = Integer( attribute->Value );

	if ( ( ! quality ) || ( quality > 0x7fffffffU ) )
	{
		return ( FALSE );
	}

	PrintText( name, length );

	printf( " %s (%u)\n", ( quality >= 3 ) && ( quality <= 5 ) ? QualityNames[quality - 3] : "unknown",
		(unsigned) quality );

	return ( TRUE );
}

// --

static S32
ShowResolution( const struct IPPAttribute *attribute, const U8 *name, U32 length )
{
	U32 cross_feed;
	U32 feed;
	U8 units;

	if ( ( attribute->Tag != IPP_TAG_RESOLUTION ) || ( attribute->ValueLength != 9 ) )
	{
		return ( FALSE );
	}

	cross_feed = Integer( attribute->Value );

	feed = Integer( attribute->Value + 4 );

	units = attribute->Value[8];

	if ( ( ! cross_feed ) || ( cross_feed > 0x7fffffffU ) || ( ! feed ) || ( feed > 0x7fffffffU ) ||
		( ( units != 3 ) && ( units != 4 ) ) )
	{
		return ( FALSE );
	}

	PrintText( name, length );

	printf( " %ux%u %s\n", (unsigned) cross_feed, (unsigned) feed, units == 3 ? "dpi" : "dpcm" );

	return ( TRUE );
}

// --

static S32
ShowNumberUp( const struct IPPAttribute *attribute, S32 supported )
{
	U32 lower;
	U32 upper;

	if ( ( attribute->Tag == IPP_TAG_INTEGER ) && ( attribute->ValueLength == 4 ) )
	{
		lower = Integer( attribute->Value );

		if ( ( ! lower ) || ( lower > IPP_NUMBER_UP_MAX ) )
		{
			return ( FALSE );
		}

		printf( "%s %u\n", supported ? "number-up-supported" : "number-up-default", (unsigned) lower );

		return ( TRUE );
	}

	if ( ( ! supported ) || ( attribute->Tag != IPP_TAG_RANGE ) || ( attribute->ValueLength != 8 ) )
	{
		return ( FALSE );
	}

	lower = Integer( attribute->Value );

	upper = Integer( attribute->Value + 4 );

	if ( ( ! lower ) || ( lower > upper ) || ( upper > IPP_NUMBER_UP_MAX ) )
	{
		return ( FALSE );
	}

	printf( "number-up-supported %u-%u\n", (unsigned) lower, (unsigned) upper );

	return ( TRUE );
}

// --

static void
ShowFinishings( const struct IPPAttribute *attribute, const U8 *name, U32 length )
{
	U32 value;

	if ( ( attribute->Tag != IPP_TAG_ENUM ) || ( attribute->ValueLength != 4 ) )
	{
		return;
	}

	value = Integer( attribute->Value );

	if ( ( value ) && ( value <= 0x7fffffffU ) )
	{
		printf( "%.*s %u\n", (int) length, (const char *) name, (unsigned) value );
	}
}

// --

static S32
ShowOrientation( const struct IPPAttribute *attribute, const U8 *name, U32 length )
{
	U32 orientation;

	if ( ( attribute->Tag != IPP_TAG_ENUM ) || ( attribute->ValueLength != 4 ) )
	{
		return ( FALSE );
	}

	orientation = Integer( attribute->Value );

	if ( ( ! orientation ) || ( orientation > 0x7fffffffU ) )
	{
		return ( FALSE );
	}

	if ( ( orientation >= IPP_ORIENTATION_FIRST ) && ( orientation < IPP_ORIENTATION_FIRST + IPP_ORIENTATION_COUNT ) )
	{
		printf( "%.*s %s\n", (int) length, (const char *) name, IPP_OrientationNames[orientation - IPP_ORIENTATION_FIRST] );
	}
	else
	{
		printf( "%.*s %u\n", (int) length, (const char *) name, (unsigned) orientation );
	}

	return ( TRUE );
}

// --

S32
IPP_Language( const U8 *text, U32 length )
{
	U32 idx;
	U32 subtag;
	U8 byte;
	S32 letter;

	if ( ( ! length ) || ( length > IPP_LANGUAGE_MAX ) )
	{
		return ( FALSE );
	}

	subtag = 0;

	for ( idx = 0; idx < length; idx++ )
	{
		byte = text[idx];
		letter = ( ( byte >= 'A' ) && ( byte <= 'Z' ) ) || ( ( byte >= 'a' ) && ( byte <= 'z' ) );

		if ( ( byte == '-' ) && ( subtag ) )
		{
			subtag = 0;

			continue;
		}

		if ( ( ( ! letter ) && ( ( ! idx ) || ( byte < '0' ) || ( byte > '9' ) ) ) || ( subtag == 8 ) )
		{
			return ( FALSE );
		}

		subtag++;
	}

	return ( subtag != 0 );
}

// --

static S32
ShowOutputBin( struct IPPAttribute attribute, const U8 *name, U32 length, const struct IPPPrinter *printer )
{
	const U8 *language;
	const U8 *encoded;

	U32 language_length;
	U32 index;
	U8 byte;

	language = NULL;
	language_length = 0;

	if ( attribute.Tag == IPP_TAG_KEYWORD )
	{
		if ( ! IPP_Keyword( attribute.Value, attribute.ValueLength ) )
		{
			return ( FALSE );
		}
	}
	else
	{
		if ( attribute.Tag == IPP_TAG_LOCALIZED_NAME )
		{
			encoded = attribute.Value;

			if ( ! ReadLocalizedValue( &attribute, IPP_OUTPUT_BIN_MAX ) )
			{
				return ( FALSE );
			}

			language = encoded + 2;
			language_length = attribute.Value - language - 2;
		}
		else if ( attribute.Tag == IPP_TAG_NAME )
		{
			language = printer->Language;
			language_length = printer->LanguageLength;
		}
		else
		{
			return ( FALSE );
		}

		if ( ( ! attribute.ValueLength ) || ( attribute.ValueLength > IPP_OUTPUT_BIN_MAX ) ||
			( memchr( attribute.Value, 0, attribute.ValueLength ) ) ||
			( ! IPP_ValidJobName( attribute.Value, attribute.ValueLength ) ) ||
			( ! IPP_Language( language, language_length ) ) )
		{
			return ( FALSE );
		}
	}

	printf( "%.*s ", (int) length, (const char *) name );

	if ( language )
	{
		printf( "name[%.*s] \"", (int) language_length, (const char *) language );

		for ( index = 0; index < attribute.ValueLength; index++ )
		{
			byte = attribute.Value[index];

			if ( ( byte < 32 ) || ( byte > 126 ) || ( byte == '\\' ) || ( byte == '"' ) || ( byte == '*' ) )
			{
				printf( "\\x%02X", (unsigned) byte );
			}
			else
			{
				putchar( byte );
			}
		}

		putchar( '"' );
	}
	else
	{
		fputs( "keyword ", stdout );

		PrintText( attribute.Value, attribute.ValueLength );
	}

	putchar( '\n' );

	return ( TRUE );
}

// --

static void
RecordPriority( const struct IPPAttribute *attribute, S32 *priority )
{
	U32 value;

	if ( ( *priority ) || ( ! attribute->NameLength ) ||
		( attribute->Tag != IPP_TAG_INTEGER ) || ( attribute->ValueLength != 4 ) )
	{
		*priority = -1;

		return;
	}

	value = Integer( attribute->Value );

	*priority = ( value ) && ( value <= IPP_PRIORITY_MAX ) ? (S32) value : -1;
}

// --

static void
ShowPrinter( const struct IPPAttribute *attribute, const U8 *name, U32 length, U8 group, struct IPPPrinter *printer )
{
	const U8 **first;
	U32 lower;
	U32 upper;
	S32 color_default;

	if ( Named( name, length, "media-default" ) )
	{
		if ( ( group == IPP_PRINTER_GROUP ) && ( attribute->NameLength ) && ( ! printer->MediaDefaultShown ) )
		{
			printer->MediaDefaultShown = ShowMedia( attribute, name, length, TRUE );
		}

		return;
	}

	if ( Named( name, length, "print-quality-default" ) )
	{
		if ( ( group == IPP_PRINTER_GROUP ) && ( attribute->NameLength ) && ( ! printer->QualityDefaultShown ) )
		{
			printer->QualityDefaultShown = ShowQuality( attribute, name, length );
		}

		return;
	}

	if ( Named( name, length, "printer-resolution-default" ) )
	{
		if ( ( group == IPP_PRINTER_GROUP ) && ( attribute->NameLength ) && ( ! printer->ResolutionDefaultShown ) )
		{
			printer->ResolutionDefaultShown = ShowResolution( attribute, name, length );
		}

		return;
	}

	if ( Named( name, length, "number-up-default" ) )
	{
		if ( ( group == IPP_PRINTER_GROUP ) && ( attribute->NameLength ) && ( ! printer->NumberUpDefaultShown ) )
		{
			printer->NumberUpDefaultShown = ShowNumberUp( attribute, FALSE );
		}

		return;
	}

	if ( Named( name, length, "orientation-requested-default" ) )
	{
		if ( ( group == IPP_PRINTER_GROUP ) && ( attribute->NameLength ) && ( ! printer->OrientationDefaultShown ) )
		{
			printer->OrientationDefaultShown = ShowOrientation( attribute, name, length );
		}

		return;
	}

	if ( Named( name, length, "output-bin-default" ) )
	{
		if ( ( group == IPP_PRINTER_GROUP ) && ( attribute->NameLength ) && ( ! printer->OutputBinDefaultShown ) )
		{
			if ( ( ! attribute->ValueLength ) && ( ( attribute->Tag == IPP_TAG_NO_VALUE ) || ( attribute->Tag == IPP_TAG_UNKNOWN ) ) )
			{
				puts( "output-bin-default unavailable" );

				printer->OutputBinDefaultShown = TRUE;
			}
			else
			{
				printer->OutputBinDefaultShown = ShowOutputBin( *attribute, name, length, printer );
			}
		}

		return;
	}

	first = NULL;

	if ( Named( name, length, "media-supported" ) )
	{
		first = &printer->MediaSupported;
	}
	else if ( Named( name, length, "print-quality-supported" ) )
	{
		first = &printer->QualitySupported;
	}
	else if ( Named( name, length, "printer-resolution-supported" ) )
	{
		first = &printer->ResolutionSupported;
	}
	else if ( Named( name, length, "number-up-supported" ) )
	{
		first = &printer->NumberUpSupported;
	}
	else if ( Named( name, length, "orientation-requested-supported" ) )
	{
		first = &printer->OrientationSupported;
	}
	else if ( Named( name, length, "output-bin-supported" ) )
	{
		first = &printer->OutputBinSupported;
	}
	else if ( Named( name, length, "finishings-default" ) )
	{
		first = &printer->FinishingsDefault;
	}
	else if ( Named( name, length, "finishings-supported" ) )
	{
		first = &printer->FinishingsSupported;
	}

	if ( first )
	{
		if ( group == IPP_PRINTER_GROUP )
		{
			// A continuation shares the original name pointer.
			if ( ! *first )
			{
				*first = name;
			}

			if ( *first == name )
			{
				if ( first == &printer->QualitySupported )
				{
					ShowQuality( attribute, name, length );
				}
				else if ( first == &printer->ResolutionSupported )
				{
					ShowResolution( attribute, name, length );
				}
				else if ( first == &printer->NumberUpSupported )
				{
					ShowNumberUp( attribute, TRUE );
				}
				else if ( first == &printer->OrientationSupported )
				{
					ShowOrientation( attribute, name, length );
				}
				else if ( first == &printer->OutputBinSupported )
				{
					ShowOutputBin( *attribute, name, length, printer );
				}
				else if ( ( first == &printer->FinishingsDefault ) || ( first == &printer->FinishingsSupported ) )
				{
					ShowFinishings( attribute, name, length );
				}
				else
				{
					ShowMedia( attribute, name, length, FALSE );
				}
			}
		}

		return;
	}

	if ( ( Named( name, length, "job-priority-default" ) ) || ( Named( name, length, "job-priority-supported" ) ) )
	{
		if ( group == IPP_PRINTER_GROUP )
		{
			RecordPriority( attribute, Named( name, length, "job-priority-default" ) ?
				&printer->PriorityDefault : &printer->PrioritySupported );
		}

		return;
	}

	if ( Named( name, length, "copies-supported" ) )
	{
		if ( ( group == IPP_PRINTER_GROUP ) && ( attribute->NameLength ) &&
			( attribute->Tag == IPP_TAG_RANGE ) && ( attribute->ValueLength == 8 ) )
		{
			lower = Integer( attribute->Value );

			upper = Integer( attribute->Value + 4 );

			if ( ( lower ) && ( lower <= upper ) && ( upper <= IPP_COPIES_MAX ) )
			{
				printf( "copies-supported %u-%u\n", (unsigned) lower, (unsigned) upper );
			}
		}

		return;
	}

	if ( ( Named( name, length, "copies-default" ) ) &&
		( ( group != IPP_PRINTER_GROUP ) || ( ! attribute->NameLength ) ||
			( attribute->Tag != IPP_TAG_INTEGER ) || ( attribute->ValueLength != 4 ) ||
			( ! Integer( attribute->Value ) ) || ( Integer( attribute->Value ) > IPP_COPIES_MAX ) ) )
	{
		return;
	}

	color_default = Named( name, length, "print-color-mode-default" );

	if ( ( ! attribute->NameLength ) && ( ( color_default ) || ( Named( name, length, "sides-default" ) ) ) )
	{
		return;
	}

	if ( ( ( Named( name, length, "sides-supported" ) ) || ( Named( name, length, "sides-default" ) ) ||
		( Named( name, length, "print-color-mode-supported" ) ) || ( color_default ) ||
		( Named( name, length, "job-hold-until-supported" ) ) ) &&
		( ( group != IPP_PRINTER_GROUP ) || ( attribute->Tag != IPP_TAG_KEYWORD ) ||
			( ! IPP_Keyword( attribute->Value, attribute->ValueLength ) ) ) )
	{
		return;
	}

	if ( color_default )
	{
		if ( printer->ColorModeDefaultShown )
		{
			return;
		}

		printer->ColorModeDefaultShown = TRUE;
	}

	if ( ( Named( name, length, "page-ranges-supported" ) ) &&
		( ( group != IPP_PRINTER_GROUP ) || ( ! attribute->NameLength ) || ( attribute->Tag != IPP_TAG_BOOLEAN ) ||
			( attribute->ValueLength != 1 ) || ( attribute->Value[0] > 1 ) ) )
	{
		return;
	}

	if ( ( ( attribute->Tag == IPP_TAG_INTEGER ) || ( attribute->Tag == IPP_TAG_ENUM ) ) &&
		( attribute->ValueLength == 4 ) )
	{
		PrintText( name, length );

		printf( " %u\n", (unsigned) Integer( attribute->Value ) );
	}
	else if ( ( attribute->Tag == IPP_TAG_BOOLEAN ) && ( attribute->ValueLength == 1 ) )
	{
		PrintText( name, length );

		puts( attribute->Value[0] ? " yes" : " no" );
	}
	else if ( ( attribute->Tag >= 0x41 ) && ( attribute->Tag <= 0x49 ) )
	{
		PrintText( name, length );

		putchar( ' ' );

		PrintText( attribute->Value, attribute->ValueLength );

		putchar( '\n' );
	}
}

// --

static void
ShowJobs( const struct IPPJob *jobs, U32 count )
{
	const struct IPPJob *job;

	U32 idx;

	if ( ! count )
	{
		puts( "No jobs returned." );
	}

	for ( idx = 0; idx < count; idx++ )
	{
		job = &jobs[idx];

		if ( ( job->ID ) && ( job->ID != IPP_VALUE_UNKNOWN ) )
		{
			printf( "job-id %u\n", (unsigned) job->ID );
		}
		else
		{
			puts( "job-id unavailable" );
		}

		if ( ! job->State )
		{
			puts( "job-state unavailable" );
		}

		ShowJob( job );

		putchar( '\n' );
	}
}

// --

static enum IPPReply
Result( const struct IPPRequest *request, const struct IPPJob *job, U32 status, S32 unsupported )
{
	const char *action;
	S32 has_id;

	has_id = ( job->ID ) && ( job->ID != IPP_VALUE_UNKNOWN );

	action = IPP_JobAction( request->Operation );

	if ( status >= 0x100 )
	{
		if ( ( ( request->Operation == IPP_GET_JOB_ATTRIBUTES ) || ( action ) ) &&
			( ( status == IPP_STATUS_NOT_FOUND ) || ( status == IPP_STATUS_GONE ) ) )
		{
			fprintf( stderr, "Job %u is unknown or no longer available (IPP status 0x%04X).\n",
				(unsigned) request->JobID, (unsigned) status );
		}
		else if ( ( action ) && ( status == IPP_STATUS_NOT_POSSIBLE ) )
		{
			fprintf( stderr, "%s for job %u rejected in its current state (IPP status 0x%04X). Check its state and reasons with status.\n",
				action, (unsigned) request->JobID, (unsigned) status );
		}
		else if ( ( action ) && ( ( status == IPP_STATUS_FORBIDDEN ) ||
			( status == IPP_STATUS_NOT_AUTHENTICATED ) || ( status == IPP_STATUS_NOT_AUTHORIZED ) ) )
		{
			fprintf( stderr, "%s for job %u denied (IPP status 0x%04X).\n",
				action, (unsigned) request->JobID, (unsigned) status );
		}
		else if ( ( action ) && ( status == IPP_STATUS_OPERATION_NOT_SUPPORTED ) )
		{
			fprintf( stderr, "%s unsupported by the printer (IPP status 0x%04X).\n", action, (unsigned) status );
		}
		else if ( ( request->Operation == IPP_VALIDATE_JOB ) && ( status == IPP_STATUS_FORMAT_NOT_SUPPORTED ) )
		{
			fprintf( stderr, "Printer does not support the requested document format (IPP status 0x%04X).\n", (unsigned) status );
		}
		else
		{
			fprintf( stderr, "Printer returned IPP status 0x%04X.\n", (unsigned) status );
		}

		return ( ( status >= 0x0400 && status < 0x0600 ) ? IPP_REPLY_REJECTED : IPP_REPLY_INVALID );
	}

	if ( request->Operation == IPP_PRINT_JOB )
	{
		printf( "Print job %u accepted (IPP status 0x%04X).\n", (unsigned) job->ID, (unsigned) status );

		ShowJob( job );
	}
	else if ( request->Operation == IPP_GET_JOB_ATTRIBUTES )
	{
		if ( ( has_id ) && ( job->ID != request->JobID ) )
		{
			fputs( "Printer returned a different job ID.\n", stderr );

			return ( IPP_REPLY_INVALID );
		}

		printf( "%s %u\n", has_id ? "job-id" : "requested-job-id", (unsigned) request->JobID );

		if ( ! job->State )
		{
			puts( "job-state unavailable" );
		}

		ShowJob( job );
	}
	else if ( request->HoldUntil )
	{
		if ( ( status == IPP_STATUS_SUBSTITUTED ) || ( status == IPP_STATUS_CONFLICTING ) || ( unsupported ) )
		{
			fprintf( stderr, "Hold request for job %u accepted, but period %s was not confirmed (IPP status 0x%04X). Check its state and reasons with status before retrying.\n",
				(unsigned) request->JobID, request->HoldUntil, (unsigned) status );

			return ( IPP_REPLY_ACCEPTED_WITH_CHANGES );
		}

		printf( "Hold request for job %u accepted with period %s (IPP status 0x%04X). Check its state and reasons with status.\n",
			(unsigned) request->JobID, request->HoldUntil, (unsigned) status );
	}
	else if ( action )
	{
		printf( "%s for job %u accepted (IPP status 0x%04X). Check its state and reasons with status.\n",
			action, (unsigned) request->JobID, (unsigned) status );
	}
	else if ( request->Operation == IPP_IDENTIFY_PRINTER )
	{
		printf( "Printer accepted the identification request (IPP status 0x%04X).\n", (unsigned) status );
	}

	return ( IPP_REPLY_OK );
}

// --

enum IPPReply
IPP_Describe( const U8 *data, U32 size, const struct IPPRequest *request )
{
	struct IPPAttribute attribute;
	struct IPPJob jobs[IPP_JOB_LIST_MAX];
	struct IPPJob *job;
	struct IPPPrinter printer;
	struct IPPValueList supplies;
	struct IPPValueList descriptions;
	enum IPPReply result;

	const U8 *limit;
	const U8 *name;
	const U8 *start;
	U32 name_length;
	U32 depth;
	U32 status;
	U32 job_count;
	U8 group;
	U8 standard_group;
	U8 tag;
	S32 job_group;
	S32 printer_group;
	S32 list_jobs;
	S32 validate;
	S32 operation_reply;
	S32 unsupported;
	S32 job_options;
	S32 progress;

	if ( ( size < 10 ) || ( ( data[0] != 1 ) && ( data[0] != 2 ) ) ||
		( Integer( data + 4 ) != request->RequestID ) || ( data[8] != IPP_OPERATION_GROUP ) )
	{
		return ( IPP_REPLY_INVALID );
	}

	job = jobs;

	memset( job, 0, sizeof( *job ) );

	memset( &printer, 0, sizeof( printer ) );

	memset( &supplies, 0, sizeof( supplies ) );

	memset( &descriptions, 0, sizeof( descriptions ) );

	status = ( (U32) data[2] << 8 ) | data[3];
	limit = data + size;
	data += 9;

	if ( data == limit )
	{
		return ( IPP_REPLY_INVALID );
	}

	data = Attribute( data, limit, &attribute );

	if ( ( ! data ) || ( data == limit ) || ( attribute.Tag != 0x47 ) || ( ! attribute.ValueLength ) ||
		( ! Named( attribute.Name, attribute.NameLength, "attributes-charset" ) ) )
	{
		return ( IPP_REPLY_INVALID );
	}

	data = Attribute( data, limit, &attribute );

	if ( ( ! data ) || ( attribute.Tag != 0x48 ) || ( ! attribute.ValueLength ) ||
		( ! Named( attribute.Name, attribute.NameLength, "attributes-natural-language" ) ) )
	{
		return ( IPP_REPLY_INVALID );
	}

	printer.Language = attribute.Value;
	printer.LanguageLength = attribute.ValueLength;

	group = IPP_OPERATION_GROUP;
	standard_group = IPP_OPERATION_GROUP;
	name = attribute.Name;
	name_length = attribute.NameLength;
	depth = 0;
	job_group = FALSE;
	printer_group = FALSE;
	job_count = 0;
	list_jobs = request->Operation == IPP_GET_JOBS;
	progress = ( list_jobs ) || ( request->Operation == IPP_GET_JOB_ATTRIBUTES );
	validate = request->Operation == IPP_VALIDATE_JOB;

	operation_reply = ( validate ) || ( list_jobs ) || ( request->Operation == IPP_IDENTIFY_PRINTER ) ||
		( IPP_JobAction( request->Operation ) != NULL );
	job_options = IPP_JobOptions( request );

	unsupported = FALSE;

	while ( data < limit )
	{
		start = data;
		tag = *data;

		if ( tag == IPP_END_ATTRIBUTES )
		{
			if ( ( depth ) || ( data + 1 != limit ) )
			{
				return ( IPP_REPLY_INVALID );
			}

			if ( ( status < 0x100 ) &&
				( ( ( request->Operation == IPP_GET_PRINTER_ATTRIBUTES ) && ( ! printer_group ) ) ||
				  ( ( request->Operation == IPP_GET_JOB_ATTRIBUTES ) && ( ! job_group ) ) ||
				  ( ( request->Operation == IPP_PRINT_JOB ) &&
				    ( ( ! job_group ) || ( ! job->ID ) || ( job->ID > IPP_JOB_ID_MAX ) || ( ! job->State ) ) ) ) )
			{
				return ( IPP_REPLY_INVALID );
			}

			result = Result( request, job, status, unsupported );

			if ( result != IPP_REPLY_OK )
			{
				return ( result );
			}

			if ( request->Supplies )
			{
				ShowSupplies( &supplies, &descriptions );
			}
			else if ( request->Operation == IPP_GET_PRINTER_ATTRIBUTES )
			{
				if ( printer.PriorityDefault > 0 )
				{
					printf( "job-priority-default %u\n", (unsigned) printer.PriorityDefault );
				}

				if ( printer.PrioritySupported > 0 )
				{
					printf( "job-priority-supported %u priority levels\n", (unsigned) printer.PrioritySupported );
				}

				ShowLoadedMedia( &printer );
			}
			else if ( list_jobs )
			{
				ShowJobs( jobs, job_count );
			}
			else if ( ( validate ) || ( request->Copies ) || ( job_options ) )
			{
				if ( ( status == IPP_STATUS_SUBSTITUTED ) || ( status == IPP_STATUS_CONFLICTING ) || ( unsupported ) )
				{
					if ( validate )
					{
						fprintf( stderr, "Printer did not validate all requested attributes (IPP status 0x%04X).\n",
							(unsigned) status );

						return ( IPP_REPLY_REJECTED );
					}

					fputs( job_options ?
						"Printer accepted the job, but the requested job options were not confirmed. Check the printer queue before retrying.\n" :
						"Printer accepted the job, but the requested copy count was not confirmed. Check the printer queue before retrying.\n", stderr );

					return ( IPP_REPLY_ACCEPTED_WITH_CHANGES );
				}

				if ( validate )
				{
					puts( job_options ? "Printer validated the requested document format and job options." :
						request->Copies ? "Printer validated the requested document format and copy count." :
						"Printer validated the requested document format." );
				}
			}

			return ( IPP_REPLY_OK );
		}

		if ( tag < 0x10 )
		{
			if ( ( request->Supplies ) && ( tag == IPP_PRINTER_GROUP ) && ( printer_group ) )
			{
				return ( IPP_REPLY_INVALID );
			}

			if ( ( depth ) || ( ( ! list_jobs ) && ( tag == IPP_JOB_GROUP ) &&
				( job_group ) && ( request->Operation != IPP_GET_PRINTER_ATTRIBUTES ) ) )
			{
				return ( IPP_REPLY_INVALID );
			}

			if ( ( list_jobs ) && ( tag == IPP_JOB_GROUP ) )
			{
				if ( ( status >= 0x100 ) || ( job_count >= IPP_JOB_LIST_MAX ) )
				{
					return ( IPP_REPLY_INVALID );
				}

				job = &jobs[job_count++];

				memset( job, 0, sizeof( *job ) );
			}
			else if ( ( operation_reply ) && ( tag < IPP_FIRST_EXTENSION_GROUP ) &&
				( ( standard_group != IPP_OPERATION_GROUP ) || ( tag != IPP_UNSUPPORTED_GROUP ) ) )
			{
				return ( IPP_REPLY_INVALID );
			}

			// Extension groups do not affect the order of the standard groups.
			if ( tag < IPP_FIRST_EXTENSION_GROUP )
			{
				standard_group = tag;
			}

			group = tag;
			job_group |= group == IPP_JOB_GROUP;
			printer_group |= group == IPP_PRINTER_GROUP;
			name = NULL;
			data++;

			continue;
		}

		data = Attribute( data, limit, &attribute );

		if ( ( ! data ) || ( ! group ) || ( ( depth ) && ( attribute.NameLength ) ) )
		{
			return ( IPP_REPLY_INVALID );
		}

		if ( attribute.NameLength )
		{
			name = attribute.Name;
			name_length = attribute.NameLength;
		}

		if ( ! name )
		{
			return ( IPP_REPLY_INVALID );
		}

		if ( ( operation_reply ) && ( group == IPP_OPERATION_GROUP ) && ( ! depth ) &&
			( ( Named( name, name_length, "attributes-charset" ) ) || ( Named( name, name_length, "attributes-natural-language" ) ) ) )
		{
			return ( IPP_REPLY_INVALID );
		}

		unsupported |= group == IPP_UNSUPPORTED_GROUP;

		if ( tag == IPP_TAG_END_COLLECTION )
		{
			if ( ( ! depth ) || ( attribute.ValueLength ) )
			{
				return ( IPP_REPLY_INVALID );
			}

			depth--;
			continue;
		}

		if ( ( ! depth ) && ( status < 0x100 ) )
		{
			if ( ( request->Operation == IPP_GET_PRINTER_ATTRIBUTES ) &&
				( ( group == IPP_PRINTER_GROUP ) || ( group == IPP_JOB_GROUP ) ) )
			{
				if ( ! request->Supplies )
				{
					if ( ( Named( name, name_length, "media-ready" ) ) || ( Named( name, name_length, "media-col-ready" ) ) )
					{
						if ( group == IPP_PRINTER_GROUP )
						{
							if ( ! RecordLoadedMedia( &printer, &attribute, name, name_length, start, &data, limit ) )
							{
								return ( IPP_REPLY_INVALID );
							}

							if ( ( attribute.Tag != IPP_TAG_BEGIN_COLLECTION ) ||
								( Named( name, name_length, "media-col-ready" ) ) )
							{
								continue;
							}
						}
					}
					else
					{
						ShowPrinter( &attribute, name, name_length, group, &printer );
					}
				}
				else if ( group == IPP_PRINTER_GROUP )
				{
					if ( ( Named( name, name_length, "printer-supply" ) ) &&
						( ! RecordSupply( &supplies, attribute, start, data, FALSE ) ) )
					{
						return ( IPP_REPLY_INVALID );
					}

					if ( ( Named( name, name_length, "printer-supply-description" ) ) &&
						( ! RecordSupply( &descriptions, attribute, start, data, TRUE ) ) )
					{
						return ( IPP_REPLY_INVALID );
					}
				}
			}
			else if ( ( group == IPP_JOB_GROUP ) && ( ! RecordJob( job, &attribute, name, name_length, start, data, progress ) ) )
			{
				return ( IPP_REPLY_INVALID );
			}
		}

		if ( tag == IPP_TAG_BEGIN_COLLECTION )
		{
			if ( attribute.ValueLength )
			{
				return ( IPP_REPLY_INVALID );
			}

			depth++;
		}
	}

	return ( IPP_REPLY_INVALID );
}

// --
