
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Legacy.h"
#include "UVCControls.h"

// --

#define UVC_CONTROL_SUBCLASS 1
#define UVC_CS_INTERFACE 0x24
#define UVC_CAMERA_TERMINAL_TYPE 0x0201
#define UVC_PU_SIGNED ( 1U << 0 )
#define UVC_PU_UNIT_STEP ( 1U << 1 )
#define UVC_PU_READ_ONLY ( 1U << 2 )
#define UVC_PU_ZERO_DEFAULT ( 1U << 3 )
#define UVC_PU_FIXED_WRITE_STEP ( 1U << 4 )

// --

enum UVCProcessingAction
{
	UVC_PU_CURRENT,
	UVC_PU_INFO,
	UVC_PU_SET
};

struct UVCProcessingControl
{
	const char *Name;
	U8 Selector;
	U8 Bit;
	U8 Length;
	U8 Flags;
	S32 Min;
	S32 Max;
};

struct UVCProcessingRange
{
	S32 Min[2];
	S32 Max[2];
	S32 Step[2];
};

// --

// UVC 1.5 §3.7.2.5 and Appendix A.9.5.
static const struct UVCProcessingControl Controls[] =
{
	{ "backlight-compensation",          0x01,  8, 2, 0,                                                               0, 65535 },
	{ "brightness",                      0x02,  0, 2, UVC_PU_SIGNED | UVC_PU_UNIT_STEP | UVC_PU_FIXED_WRITE_STEP, -32768, 32767 },
	{ "contrast",                        0x03,  1, 2, UVC_PU_UNIT_STEP | UVC_PU_FIXED_WRITE_STEP,                      0, 65535 },
	{ "gain",                            0x04,  9, 2, UVC_PU_UNIT_STEP | UVC_PU_FIXED_WRITE_STEP,                      0, 65535 },
	{ "power-line-frequency",            0x05, 10, 1, 0,                                                               0,     3 },
	{ "hue",                             0x06,  2, 2, UVC_PU_SIGNED | UVC_PU_ZERO_DEFAULT,                        -18000, 18000 },
	{ "saturation",                      0x07,  3, 2, UVC_PU_UNIT_STEP,                                                0, 65535 },
	{ "sharpness",                       0x08,  4, 2, UVC_PU_UNIT_STEP,                                                0, 65535 },
	{ "gamma",                           0x09,  5, 2, 0,                                                               1,   500 },
	{ "white-balance-temperature",       0x0a,  6, 2, 0,                                                               0, 65535 },
	{ "white-balance-temperature-auto",  0x0b, 12, 1, 0,                                                               0,     1 },
	{ "white-balance-component",         0x0c,  7, 4, 0,                                                               0, 65535 },
	{ "white-balance-component-auto",    0x0d, 13, 1, 0,                                                               0,     1 },
	{ "digital-multiplier",              0x0e, 14, 2, UVC_PU_UNIT_STEP,                                                0, 65535 },
	{ "digital-multiplier-limit",        0x0f, 15, 2, UVC_PU_UNIT_STEP,                                                0, 65535 },
	{ "hue-auto",                        0x10, 11, 1, 0,                                                               0,     1 },
	{ "analog-video-standard",           0x11, 16, 1, UVC_PU_READ_ONLY,                                                0,     5 },
	{ "analog-lock-status",              0x12, 17, 1, UVC_PU_READ_ONLY,                                                0,     1 },
	{ "contrast-auto",                   0x13, 18, 1, 0,                                                               0,     1 },
};

// --

static S32
ControlSupported( const U8 *data, U32 size, U32 id, U8 type, U8 bit )
{
	const U8 *desc;
	U32 offset;
	U32 length;
	U32 total;
	U32 version;
	U32 minimum;
	U32 bitmap;
	S32 supported;

	if ( ( size < 12 ) || ( data[0] < 12 ) || ( data[0] > size ) ||
		( data[1] != UVC_CS_INTERFACE ) || ( data[2] != 1 ) || ( data[11] != data[0] - 12 ) )
	{
		return ( FALSE );
	}

	total = data[5] | ( (U32) data[6] << 8 );

	if ( ( total < data[0] ) || ( total > size ) ||
		( ( size - total >= 2 ) && ( data[total + 1] == UVC_CS_INTERFACE ) ) )
	{
		return ( FALSE );
	}

	// UVC 1.1 added bmVideoStandards after iProcessing.
	version = data[3] | ( (U32) data[4] << 8 );
	minimum = version >= 0x0110 ? 10 : 9;
	bitmap = bit / 8;
	supported = FALSE;

	for ( offset = data[0]; offset + 3 <= total; offset += length )
	{
		desc = data + offset;
		length = desc[0];

		if ( ( length < 3 ) || ( length > total - offset ) || ( desc[1] != UVC_CS_INTERFACE ) )
		{
			return ( FALSE );
		}

		// Unit and terminal IDs are unique within a VideoControl interface.
		if ( ( length >= 4 ) && ( desc[2] >= 2 ) && ( desc[2] <= 7 ) && ( desc[3] == id ) )
		{
			if ( ( supported ) || ( desc[2] != type ) )
			{
				return ( FALSE );
			}

			if ( type == UVC_INPUT_TERMINAL )
			{
				if ( ( length < 15 ) || ( ( desc[4] | ( (U32) desc[5] << 8 ) ) != UVC_CAMERA_TERMINAL_TYPE ) ||
					( desc[14] != length - 15 ) || ( bitmap >= desc[14] ) ||
					( ! ( desc[15 + bitmap] & ( 1U << ( bit % 8 ) ) ) ) )
				{
					return ( FALSE );
				}
			}
			else
			{
				// Linux UVC gadgets can retain a two-byte bitmap with bcdUVC 1.5.
				if ( ( length <= minimum ) || ( desc[7] != length - minimum ) ||
					( ( version == 0x0150 ) && ( ( desc[7] < 2 ) || ( desc[7] > 3 ) ) ) ||
					( bitmap >= desc[7] ) || ( ! ( desc[8 + bitmap] & ( 1U << ( bit % 8 ) ) ) ) )
				{
					return ( FALSE );
				}
			}

			supported = TRUE;
		}
	}

	return ( ( offset == total ) && ( supported ) );
}

// --

static S32
ControlVersion( const struct LegacyTarget *target, U32 id, U8 type, U8 bit )
{
	const U8 *desc;
	U8 *config;
	U32 size;
	U32 offset;
	U32 length;
	S32 supported;

	config = Legacy_Config( &target->Interface.FKT_ID, &size );

	if ( ! config )
	{
		return ( FALSE );
	}

	supported = FALSE;

	for ( offset = 0; offset + 2 <= size; offset += length )
	{
		desc = config + offset;
		length = desc[0];

		if ( ( length < 2 ) || ( length > size - offset ) )
		{
			break;
		}

		if ( ( length >= 9 ) && ( desc[1] == DSCTYPE_Interface ) && ( desc[2] == target->Interface.IFC_Num ) &&
			( ! desc[3] ) && ( desc[5] == USBCLASS_Video ) && ( desc[6] == UVC_CONTROL_SUBCLASS ) )
		{
			if ( ControlSupported( desc + length, size - offset - length, id, type, bit ) )
			{
				supported = desc[length + 3] | ( (U32) desc[length + 4] << 8 );
			}

			break;
		}
	}

	free( config );

	return ( supported );
}

// --

S32
Legacy_UVCHasControl( const struct LegacyTarget *target, U32 id, U8 type, U8 bit )
{
	return ( ControlVersion( target, id, type, bit ) != 0 );
}

// --

static const struct UVCProcessingControl *
FindControl( const char *command, enum UVCProcessingAction *action )
{
	const struct UVCProcessingControl *control;

	size_t length;
	S32 set;
	U32 i;

	set = ! strncmp( command, "set-", 4 );

	if ( set )
	{
		command += 4;
	}

	for ( i = 0 ; i < sizeof( Controls ) / sizeof( Controls[0] ) ; i++ )
	{
		control = &Controls[i];

		length = strlen( control->Name );

		if ( strncmp( command, control->Name, length ) )
		{
			continue;
		}

		if ( ! command[length] )
		{
			if ( ( set ) && ( control->Flags & UVC_PU_READ_ONLY ) )
			{
				break;
			}

			*action = set ? UVC_PU_SET : UVC_PU_CURRENT;

			return ( control );
		}

		if ( ( ! set ) && ( ! ( control->Flags & UVC_PU_READ_ONLY ) ) &&
			( ! strcmp( command + length, "-info" ) ) )
		{
			*action = UVC_PU_INFO;

			return ( control );
		}
	}

	return ( NULL );
}

// --

S32
Legacy_UVCProcessingCommand( const char *command, S32 write )
{
	enum UVCProcessingAction action;

	if ( ! FindControl( command, &action ) )
	{
		return ( FALSE );
	}

	return ( ( action == UVC_PU_SET ) == write );
}

// --

static S32
ReadControl( struct USB2_Register *reg, U16 index, const struct UVCProcessingControl *control, U8 request, S32 *value )
{
	U8 data[4];

	if ( Legacy_Control( reg, UVC_CONTROL_IN, request, control->Selector << 8, index, data, control->Length ) != control->Length )
	{
		return ( FALSE );
	}

	if ( control->Length == 1 )
	{
		value[0] = data[0];

		return ( value[0] <= control->Max );
	}

	value[0] = data[0] | ( (U32) data[1] << 8 );

	if ( control->Length == 4 )
	{
		value[1] = data[2] | ( (U32) data[3] << 8 );
	}

	if ( ( control->Flags & UVC_PU_SIGNED ) && ( request != UVC_GET_RES ) && ( value[0] >= 0x8000 ) )
	{
		value[0] -= 0x10000;
	}

	return ( ( request == UVC_GET_RES ) || ( ( value[0] >= control->Min ) && ( value[0] <= control->Max ) ) );
}

// --

static S32
ReadRange( struct USB2_Register *reg, U16 index, const struct UVCProcessingControl *control,
	struct UVCProcessingRange *range, U32 count, S32 writing )
{
	U32 i;

	if ( ( ! ReadControl( reg, index, control, UVC_GET_MIN, range->Min ) ) ||
		( ! ReadControl( reg, index, control, UVC_GET_MAX, range->Max ) ) )
	{
		return ( FALSE );
	}

	// Keep the existing write sequence for brightness, contrast and gain.
	if ( ( writing ) && ( control->Flags & UVC_PU_FIXED_WRITE_STEP ) )
	{
		range->Step[0] = 1;
	}
	else if ( ! ReadControl( reg, index, control, UVC_GET_RES, range->Step ) )
	{
		return ( FALSE );
	}

	for ( i = 0 ; i < count ; i++ )
	{
		if ( ( range->Min[i] > range->Max[i] ) || ( range->Step[i] <= 0 ) ||
			( ( control->Flags & UVC_PU_UNIT_STEP ) && ( range->Step[i] != 1 ) ) ||
			( ( range->Max[i] - range->Min[i] ) % range->Step[i] ) )
		{
			return ( FALSE );
		}
	}

	return ( TRUE );
}

// --

static S32
InRange( const struct UVCProcessingRange *range, U32 component, S32 value )
{
	return ( ( value >= range->Min[component] ) && ( value <= range->Max[component] ) &&
		( ! ( ( value - range->Min[component] ) % range->Step[component] ) ) );
}

// --

static S32
ShowControlInfo( struct USB2_Register *reg, U16 index, const struct UVCProcessingControl *control, U32 count )
{
	struct UVCProcessingRange range;

	S32 default_value[2];
	U32 i;

	if ( ( ( control->Length != 1 ) && ( ! ReadRange( reg, index, control, &range, count, FALSE ) ) ) ||
		( ! ReadControl( reg, index, control, UVC_GET_DEF, default_value ) ) )
	{
		fprintf( stderr, "Could not read valid UVC %s limits or default.\n", control->Name );

		return ( FALSE );
	}

	if ( control->Length == 1 )
	{
		printf( "UVC interface %u, Processing Unit %u, %s default %d\n",
			(unsigned) index & 0xff, (unsigned) index >> 8, control->Name, (int) default_value[0] );

		return ( TRUE );
	}

	for ( i = 0 ; i < count ; i++ )
	{
		if ( ( ! InRange( &range, i, default_value[i] ) ) || ( ( control->Flags & UVC_PU_ZERO_DEFAULT ) && ( default_value[i] ) ) )
		{
			fprintf( stderr, "Invalid UVC %s default.\n", control->Name );

			return ( FALSE );
		}
	}

	for ( i = 0 ; i < count ; i++ )
	{
		printf( "UVC interface %u, Processing Unit %u, %s%s minimum %d, maximum %d, resolution %d, default %d\n",
			(unsigned) index & 0xff, (unsigned) index >> 8, control->Name,
			count == 1 ? "" : i == 0 ? " blue" : " red",
			(int) range.Min[i], (int) range.Max[i], (int) range.Step[i], (int) default_value[i] );
	}

	return ( TRUE );
}

// --

static S32
ParseControlValue( const struct UVCProcessingControl *control, const char *text, U32 count, S32 *value )
{
	const char *digits;
	char *end;
	long parsed;
	U32 i;

	for ( i = 0 ; i < count ; i++ )
	{
		digits = text;

		if ( ( control->Flags & UVC_PU_SIGNED ) && ( ( text[0] == '-' ) || ( text[0] == '+' ) ) )
		{
			digits++;
		}

		if ( ( *digits < '0' ) || ( *digits > '9' ) )
		{
			return ( FALSE );
		}

		parsed = strtol( text, &end, 10 );

		if ( ( *end != ( i + 1 == count ? '\0' : ',' ) ) || ( parsed < control->Min ) || ( parsed > control->Max ) )
		{
			return ( FALSE );
		}

		value[i] = parsed;
		text = end + 1;
	}

	return ( TRUE );
}

// --

static S32
SetControl( struct USB2_Register *reg, U16 index, const struct UVCProcessingControl *control, U8 info,
	const S32 *value, U32 count )
{
	struct UVCProcessingRange range;

	U8 data[4];
	U16 raw;
	S32 actual[2];
	U32 i;

	if ( ( ! ( info & UVC_INFO_SET ) ) || ( info & ( UVC_INFO_SET_DISABLED | UVC_INFO_ASYNC ) ) )
	{
		fprintf( stderr, "Selected UVC %s control does not allow synchronous SET requests.\n", control->Name );

		return ( FALSE );
	}

	if ( control->Length == 1 )
	{
		data[0] = value[0];
	}
	else
	{
		if ( ! ReadRange( reg, index, control, &range, count, TRUE ) )
		{
			fprintf( stderr, "Could not read valid UVC %s limits and resolution.\n", control->Name );

			return ( FALSE );
		}

		for ( i = 0 ; i < count ; i++ )
		{
			if ( ! InRange( &range, i, value[i] ) )
			{
				fprintf( stderr, "UVC %s%s must be from %d to %d in steps of %d.\n", control->Name,
					count == 1 ? "" : i == 0 ? " blue" : " red",
					(int) range.Min[i], (int) range.Max[i], (int) range.Step[i] );

				return ( FALSE );
			}

			raw = (U16) value[i];
			data[i * 2] = raw;
			data[i * 2 + 1] = raw >> 8;
		}
	}

	if ( Legacy_Control( reg, UVC_CONTROL_OUT, UVC_SET_CUR, control->Selector << 8, index, data, control->Length ) != control->Length )
	{
		fprintf( stderr, "UVC %s SET request failed. The change could not be confirmed.\n", control->Name );

		return ( FALSE );
	}

	if ( ! ReadControl( reg, index, control, UVC_GET_CUR, actual ) )
	{
		fprintf( stderr, "Could not read back UVC %s. The change could not be confirmed.\n", control->Name );

		return ( FALSE );
	}

	for ( i = 0 ; i < count ; i++ )
	{
		if ( actual[i] != value[i] )
		{
			fprintf( stderr, "UVC %s%s change could not be confirmed. Requested %d, read back %d.\n", control->Name,
				count == 1 ? "" : i == 0 ? " blue" : " red", (int) value[i], (int) actual[i] );

			return ( FALSE );
		}
	}

	return ( TRUE );
}

// --

S32
Legacy_UVCProcessing( struct USB2_Register *reg, const struct LegacyTarget *target, const char *command,
	const char *unit_text, const char *set_text )
{
	const struct UVCProcessingControl *control;
	struct UVCProcessingControl version_control;
	enum UVCProcessingAction action;

	U32 unit;
	S32 version;
	U32 count;
	U16 index;
	U8 info;
	S32 value[2];

	control = FindControl( command, &action );

	if ( ( ! control ) || ( ( action == UVC_PU_SET ) != ( set_text != NULL ) ) )
	{
		return ( FALSE );
	}

	if ( ( ! Legacy_Number( unit_text, 255, &unit ) ) || ( ! unit ) || ( target->Interface.IFC_Num > 255 ) )
	{
		fputs( "UVC Processing Unit ID must be an integer from 1 to 255.\n", stderr );

		return ( FALSE );
	}

	version = ControlVersion( target, unit, UVC_PROCESSING_UNIT, control->Bit );

	if ( ! version )
	{
		fprintf( stderr, "Selected UVC Processing Unit does not advertise %s.\n", control->Name );

		return ( FALSE );
	}

	if ( ( control->Selector == 0x05 ) && ( version < 0x0150 ) )
	{
		version_control = *control;
		version_control.Max = 2;
		control = &version_control;
	}

	count = control->Length == 4 ? 2 : 1;

	if ( ( set_text ) && ( ! ParseControlValue( control, set_text, count, value ) ) )
	{
		fprintf( stderr, "Invalid UVC %s value. Expected %s.\n", control->Name,
			count == 1 ? "a decimal integer in range" : "two decimal integers as BLUE,RED" );

		return ( FALSE );
	}

	index = ( unit << 8 ) | target->Interface.IFC_Num;

	if ( Legacy_Control( reg, UVC_CONTROL_IN, UVC_GET_INFO, control->Selector << 8, index, &info, 1 ) != 1 )
	{
		fprintf( stderr, "Could not read UVC %s capabilities.\n", control->Name );

		return ( FALSE );
	}

	if ( ! ( info & UVC_INFO_GET ) )
	{
		fprintf( stderr, "Selected UVC Processing Unit does not support %s GET requests.\n", control->Name );

		return ( FALSE );
	}

	if ( action == UVC_PU_INFO )
	{
		return ( ShowControlInfo( reg, index, control, count ) );
	}

	if ( action == UVC_PU_SET )
	{
		if ( ! SetControl( reg, index, control, info, value, count ) )
		{
			return ( FALSE );
		}
	}
	else if ( ! ReadControl( reg, index, control, UVC_GET_CUR, value ) )
	{
		fprintf( stderr, "Could not read current UVC %s.\n", control->Name );

		return ( FALSE );
	}

	if ( count == 1 )
	{
		printf( "UVC interface %u, Processing Unit %u, %s %d\n",
			(unsigned) target->Interface.IFC_Num, (unsigned) unit, control->Name, (int) value[0] );
	}
	else
	{
		printf( "UVC interface %u, Processing Unit %u, %s blue %d, red %d\n",
			(unsigned) target->Interface.IFC_Num, (unsigned) unit, control->Name, (int) value[0], (int) value[1] );
	}

	return ( TRUE );
}

// --
