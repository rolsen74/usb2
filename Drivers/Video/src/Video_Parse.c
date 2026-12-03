/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"

// --

static U32
Video_FrameInterval( const U8 *data, U32 length, U32 *number )
{
	U32 interval;
	U32 preferred;
	U32 index;
	U32 count;

	preferred = Video_LE32( & data[( data[2] == 0x11 ) ? 17 : 21] );
	count = data[( data[2] == 0x11 ) ? 21 : 25];

	if ( count )
	{
		if ( length < 26 + 4 * count )
		{
			return ( 0 );
		}

		for ( index = 0; index < count; index++ )
		{
			interval = Video_LE32( & data[26 + 4 * index] );

			if ( ( interval ) && ( --*number == 0 ) )
			{
				return ( interval );
			}
		}
	}
	else if ( length >= 38 )
	{
		if ( ( Video_ValidInterval( data, length, preferred ) ) && ( --*number == 0 ) )
		{
			return ( preferred );
		}

		// Offer the bounds and the default for a continuous interval range.
		for ( index = 26; index <= 30; index += 4 )
		{
			interval = Video_LE32( & data[index] );

			if ( ( Video_ValidInterval( data, length, interval ) ) && ( interval != preferred ) &&
				( ( index == 26 ) || ( interval != Video_LE32( & data[26] ) ) ) &&
				( --*number == 0 ) )
			{
				return ( interval );
			}
		}
	}

	return ( 0 );
}

// --

SEC_CODE S32
Video_ValidInterval( const U8 *data, U32 length, U32 interval )
{
	U32 count;
	U32 index;
	U32 minimum;
	U32 step;

	count = data[( data[2] == 0x11 ) ? 21 : 25];

	if ( ! interval )
	{
		return ( FALSE );
	}

	if ( ! count )
	{
		if ( length < 38 )
		{
			return ( FALSE );
		}

		minimum = Video_LE32( & data[26] );
		step = Video_LE32( & data[34] );

		return ( ( interval >= minimum ) && ( interval <= Video_LE32( & data[30] ) ) &&
			( ( ! step ) || ( ( interval - minimum ) % step == 0 ) ) );
	}

	if ( length < 26 + 4 * count )
	{
		return ( FALSE );
	}

	for ( index = 0; index < count; index++ )
	{
		if ( Video_LE32( & data[26 + 4 * index] ) == interval )
		{
			return ( TRUE );
		}
	}

	return ( FALSE );
}

// --

static void
Video_Color( struct VideoMode *mode, const U8 *data, U32 remaining, U8 subtype )
{
	U32 length;

	while( remaining >= 2 )
	{
		length = data[0];

		if ( ( length < 3 ) || ( length > remaining ) || ( data[1] != 0x24 ) )
		{
			break;
		}

		if ( ( data[2] == 0x0d ) && ( length >= 6 ) )
		{
			mode->ColorPrimaries = data[3];
			mode->TransferCharacteristics = data[4];
			mode->MatrixCoefficients = data[5];

			break;
		}

		if ( ( data[2] != subtype ) && ( data[2] != 3 ) )
		{
			break;
		}

		data += length;
		remaining -= length;
	}
}

// --

static U32
Video_SlowestInterval( const U8 *data, U32 length )
{
	U32 count;
	U32 interval;
	U32 index;
	U32 slowest;

	count = data[( data[2] == 0x11 ) ? 21 : 25 ];

	if ( ! count )
	{
		return ( length >= 38 ? Video_LE32( data + 30 ) : 0 );
	}

	if ( length < 26 + 4 * count )
	{
		return ( 0 );
	}

	slowest = 0;

	for ( index = 0; index < count; index++ )
	{
		interval = Video_LE32( data + 26 + 4 * index );
		slowest = MAX( slowest, interval );
	}

	return ( slowest );
}

// --

static S32
ParseMode( struct VideoUnit *unit, U32 *ordinal, struct VideoMode *mode, const struct VideoMode *tried, U32 attempts, S32 newer )
{

struct USB2_Config_Desc *config;

const U8 *data;
U32 remaining;
U32 length;
U32 format;
U32 interval;
U32 wanted;
U32 number;
U32 intervalNumber;
U32 candidate;
U32 revisit;
U32 priorFrame;
U32 bestRevisit;
U32 attempt;
U32 area;
U8 frameSubtype;
U8 active;
U8 alt;
U8 index;
U8 defaultFrame;
U8 selectedDefault;
U8 interlace;

	number = *ordinal;
	bestRevisit = 2;

	if ( unit->OV534 )
	{
		return ( ( newer != 1 ) && ( Video_OV534_Mode( unit, number, mode ) ) );
	}

	config = (PTR) unit->StartMsg->ConfigDescriptors;

	if ( ( ! config ) || ( config->Length < sizeof( struct USB2_Config_Desc ) ) ||
		( config->DescriptorType != DSCTYPE_Configuration ) )
	{
		return ( FALSE );
	}

	remaining = LE_SWAP16( config->TotalLength );
	data = (PTR) config;
	format = 0;
	wanted = number;
	mode->Format.Width = 0;
	mode->Format.Format = 0;
	mode->FrameDescriptor = NULL;
	index = 0;
	defaultFrame = 0;
	selectedDefault = 0;
	interlace = 0;
	frameSubtype = 0;
	active = FALSE;
	alt = 0;

	while( remaining >= 2 )
	{
		length = data[0];

		if ( ( length < 2 ) || ( length > remaining ) )
		{
			return ( FALSE );
		}

		if ( ( data[1] == DSCTYPE_Interface ) && ( length >= sizeof( struct USB2_Interface_Desc ) ) )
		{
			active = ( data[2] == unit->InterfaceNr ) && ( data[5] == 0x0e ) && ( data[6] == 0x02 );
			alt = data[3];
		}
		else if ( ( active ) && ( ! alt ) && ( data[1] == 0x24 ) && ( length >= 4 ) )
		{
			if ( ( data[2] == 0x06 ) && ( length >= 11 ) )
			{
				format = VIDEO_FORMAT_MJPEG;
				frameSubtype = 0x07;
				index = data[3];
				defaultFrame = data[6];
				interlace = data[9];
			}
			else if ( ( ( data[2] == 0x04 ) || ( data[2] == 0x10 ) ) &&
				( length >= ( data[2] == 0x10 ? 28 : 27 ) ) &&
				( Video_LE32( data + 9 ) == 0x00100000 ) &&
				( Video_LE32( data + 13 ) == 0xaa000080 ) && ( Video_LE32( data + 17 ) == 0x719b3800 ) )
			{
				format = 0;

				if ( data[2] == 0x04 )
				{
					if ( ( Video_LE32( data + 5 ) == 0x32595559 ) && ( data[21] == 16 ) )
					{
						format = VIDEO_FORMAT_YUY2;
					}
					else if ( ( Video_LE32( data + 5 ) == 0x3231564e ) && ( data[21] == 12 ) )
					{
						format = VIDEO_FORMAT_NV12;
					}

					frameSubtype = 0x05;
				}
				else if ( ( Video_LE32( data + 5 ) == 0x34363248 ) && ( data[27] == 1 ) )
				{
					format = VIDEO_FORMAT_H264;
					frameSubtype = 0x11;
				}

				index = data[3];
				defaultFrame = data[22];
				interlace = data[25];
			}
			else if ( ( data[2] == 0x04 ) || ( data[2] == 0x06 ) || ( data[2] == 0x10 ) ||
				( data[2] == 0x01 ) )
			{
				format = 0;
			}

			if ( ( format ) && ( ( newer < 0 ) || ( ( format > VIDEO_FORMAT_YUY2 ) == newer ) ) &&
				( index ) && ( length >= 26 ) && ( data[3] ) &&
				( data[2] == frameSubtype ) && ( Video_LE16( & data[5] ) ) && ( Video_LE16( & data[7] ) ) &&
				( ( ( format != VIDEO_FORMAT_YUY2 ) && ( format != VIDEO_FORMAT_NV12 ) ) || ( ! ( data[5] & 1 ) ) ) &&
				( ( format != VIDEO_FORMAT_NV12 ) || ( ! ( data[7] & 1 ) ) ) )
			{
				interval = 0;
				if ( number )
				{
					interval = Video_FrameInterval( data, length, & wanted );
				}
				else if ( attempts )
				{
					revisit = 0;
					interval = Video_SlowestInterval( data, length );

					for ( attempt = 0; attempt < attempts; attempt++ )
					{
						if ( ( tried[attempt].FormatIndex == index ) && ( tried[attempt].FrameIndex == data[3] ) )
						{
							revisit = 1;

							break;
						}
					}

					priorFrame = attempt;

					if ( revisit )
					{
						interval = 0;

						for ( intervalNumber = 1; ; intervalNumber++ )
						{
							wanted = intervalNumber;

							candidate = Video_FrameInterval( data, length, &wanted );

							if ( ! candidate )
							{
								break;
							}

							for ( attempt = 0; attempt < attempts; attempt++ )
							{
								if ( ( tried[attempt].FormatIndex == index ) && ( tried[attempt].FrameIndex == data[3] ) &&
									( tried[attempt].Format.FrameInterval == candidate ) )
								{
									break;
								}
							}

							if ( attempt == attempts )
							{
								interval = MAX( interval, candidate );
							}
						}
					}

					if ( attempts == 3 )
					{
						revisit = ! revisit ? 1 : ( priorFrame == 0 ? 0 : 2 );
					}

					area = (U32) Video_LE16( data + 5 ) * Video_LE16( data + 7 );

					if ( ( revisit > bestRevisit ) ||
						( ( revisit == bestRevisit ) && ( mode->Format.Width ) &&
							( ( area > mode->Format.Width * mode->Format.Height ) ||
							  ( ( area == mode->Format.Width * mode->Format.Height ) && ( interval <= mode->Format.FrameInterval ) ) ) ) )
					{
						interval = 0;
					}
					else if ( interval )
					{
						bestRevisit = revisit;
					}
				}
				else if ( ( ! mode->Format.Width ) ||
					( format < mode->Format.Format ) ||
					( ( index == mode->FormatIndex ) && ( format == mode->Format.Format ) &&
						( ! selectedDefault ) && ( data[3] == defaultFrame ) ) )
				{
					interval = Video_LE32( & data[( data[2] == 0x11 ) ? 17 : 21] );

					if ( ! Video_ValidInterval( data, length, interval ) )
					{
						wanted = 1;

						if ( data[( data[2] == 0x11 ) ? 21 : 25] )
						{
							interval = Video_FrameInterval( data, length, & wanted );
						}
						else
						{
							interval = length >= 38 ? Video_LE32( & data[26] ) : 0;
						}
					}
				}

				if ( ( interval ) && ( Video_ValidInterval( data, length, interval ) ) )
				{
					mode->Format.Width = Video_LE16( & data[5] );
					mode->Format.Height = Video_LE16( & data[7] );
					mode->Format.MaxFrameSize = ( format == VIDEO_FORMAT_H264 ) ? 0 : Video_LE32( & data[17] );
					mode->Format.FrameInterval = interval;
					mode->Format.Format = format;
					mode->Format.VendorID = unit->StartMsg->VendorID;
					mode->Format.DeviceID = unit->StartMsg->DeviceID;
					mode->FrameDescriptor = data;
					mode->FormatIndex = index;
					mode->FrameIndex = data[3];
					selectedDefault = data[3] == defaultFrame;
					mode->InterlaceFlags = interlace;
					mode->ColorPrimaries = 0;
					mode->TransferCharacteristics = 0;
					mode->MatrixCoefficients = 0;

					Video_Color( mode, data + length, remaining - length, data[2] );

					if ( number )
					{
						return ( TRUE );
					}
				}
			}
		}

		data += length;
		remaining -= length;
	}

	*ordinal = wanted;

	return ( ( ! number ) && ( mode->Format.Width ) );
}

// --
SEC_CODE S32
Video_Parse( struct VideoUnit *unit, U32 number, struct VideoMode *mode )
{
	if ( ParseMode( unit, &number, mode, NULL, 0, 0 ) )
	{
		return ( TRUE );
	}

	return ( ParseMode( unit, &number, mode, NULL, 0, 1 ) );
}

// --

SEC_CODE S32
Video_ParseFallback( struct VideoUnit *unit, struct VideoMode *mode, const struct VideoMode *tried, U32 attempts )
{
	U32 number;

	number = 0;

	return ( ParseMode( unit, &number, mode, tried, attempts, -1 ) );
}

// --
