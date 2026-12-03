/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"
#include <devices/usb2iso.h>

// --

#define AUDIO_SPLIT_PAYLOAD 188U

static U32
Audio_Rate24( const U8 *data )
{
	return ( (U32) data[0] | ( (U32) data[1] << 8 ) | ( (U32) data[2] << 16 ) );
}

// --

static U32
Audio_SelectRate( const U8 *format, U32 capacity, U32 interval, U8 rate_index, U8 frequency, S32 highest, U32 preferred )
{
	U32 limit;
	U32 rate;
	U32 low;
	U32 high;
	U32 count;
	U32 index;
	U32 selected;

	count = format[rate_index];
	limit = rate_index == 8 ? ~0U : (U64) ( capacity / ( format[4] * format[5] ) ) * 1000000U / interval;

	if ( ! count )
	{
		low = Audio_Rate24( format + rate_index + 1 );

		high = Audio_Rate24( format + rate_index + 4 );

		high = MIN( high, limit );

		if ( ( ! frequency ) || ( ! low ) || ( low > high ) )
		{
			return ( 0 );
		}

		rate = preferred ? preferred : MAX( low, MIN( high, 48000U ) );

		return ( ( ( rate >= low ) && ( rate <= high ) && ( (U64) rate * interval >= 1000000U ) ) ? rate : 0 );
	}

	if ( ( count > 1 ) && ( ! frequency ) )
	{
		return ( 0 );
	}

	selected = 0;

	for( index = 0; index < count; index++ )
	{
		rate = Audio_Rate24( format + rate_index + 1 + 3 * index );

		if ( ( rate ) && ( ( ! preferred ) || ( rate == preferred ) ) &&
			( rate <= limit ) && ( (U64) rate * interval >= 1000000U ) )
		{
			if ( ! highest )
			{
				return ( rate );
			}

			selected = MAX( selected, rate );
		}
	}

	return ( selected );
}

// --

SEC_CODE S32
Audio_Rate_Valid( struct AudioUnit *unit, U32 sample_rate )
{
	const U8 *format;

	U64 samples;
	U32 count;
	U32 index;

	if ( ( ! AUDIO_CLOCK_ENTITIES( unit ) ) && ( ! unit->FrequencyControl ) )
	{
		return ( sample_rate == unit->Format.SampleRate );
	}

	samples = (U64) sample_rate * unit->IntervalUS;

	if ( ( samples < 1000000U ) ||
		( ( unit->Format.Encoding != AUDIO_ENCODING_USB_PACKETS ) &&
		  ( samples > (U64) Audio_FramesPerInterval( unit ) * 1000000U ) ) )
	{
		return ( FALSE );
	}

	if ( AUDIO_CLOCK_ENTITIES( unit ) )
	{
		return ( Audio_ClockSupportsRate( unit, sample_rate ) );
	}

	format = unit->RateDescriptor;
	count = format[unit->RateIndex];

	if ( ! count )
	{
		return ( ( sample_rate >= Audio_Rate24( format + unit->RateIndex + 1 ) ) &&
			( sample_rate <= Audio_Rate24( format + unit->RateIndex + 4 ) ) );
	}

	for( index = 0; index < count; index++ )
	{
		if ( sample_rate == Audio_Rate24( format + unit->RateIndex + 1 + 3 * index ) )
		{
			return ( TRUE );
		}
	}

	return ( FALSE );
}

// --

SEC_CODE void
Audio_EndpointRates( struct AudioUnit *unit, struct AudioEndpoint *endpoint )
{
	const U8 *format;
	U32 count;
	U32 index;
	U32 rate;
	U32 limit;

	format = unit->RateDescriptor;
	endpoint->RateCount = 0;
	endpoint->MinimumRate = 0;
	endpoint->MaximumRate = 0;

	if ( AUDIO_CLOCK_ENTITIES( unit ) )
	{
		Audio_ClockEndpointRates( unit, endpoint );

		return;
	}

	if ( ! unit->FrequencyControl )
	{
		endpoint->Rates[0] = unit->Format.SampleRate;
		endpoint->RateCount = 1;

		return;
	}

	count = MIN( format[unit->RateIndex], AUDIO_ENDPOINT_MAX_RATES );

	if ( ! count )
	{
		limit = unit->Format.Encoding == AUDIO_ENCODING_USB_PACKETS ? ~0U :
			(U64) Audio_FramesPerInterval( unit ) * 1000000U / unit->IntervalUS;

		endpoint->MinimumRate = Audio_Rate24( format + unit->RateIndex + 1 );

		endpoint->MinimumRate = MAX( endpoint->MinimumRate, ( 1000000U + unit->IntervalUS - 1 ) / unit->IntervalUS );

		endpoint->MaximumRate = Audio_Rate24( format + unit->RateIndex + 4 );

		endpoint->MaximumRate = MIN( endpoint->MaximumRate, limit );

		return;
	}

	for( index = 0; index < count; index++ )
	{
		rate = Audio_Rate24( format + unit->RateIndex + 1 + 3 * index );

		if ( Audio_Rate_Valid( unit, rate ) )
		{
			endpoint->Rates[endpoint->RateCount++] = rate;
		}
	}
}

// --

static S32
Audio_ProbeClock( struct AudioUnit *unit, U32 config_size, U16 terminal, U8 endpoint )
{
	U32 index;
	U32 key;

	if ( ! Audio_FindClock( unit, config_size, terminal, endpoint, &unit->Clock ) )
	{
		return ( FALSE );
	}

	key = ( (U32) unit->Clock.Interface << 16 ) | unit->Clock.Entity;

	for( index = 0; index < unit->ClockProbes; index++ )
	{
		if ( unit->ClockKeys[index] == key )
		{
			unit->ClockOriginalSourceRate = unit->ClockRates[index];

			return ( unit->ClockProbeValid[index] );
		}
	}

	if ( unit->ClockProbes == AUDIO_CLOCK_PROBE_LIMIT )
	{
		return ( FALSE );
	}

	unit->ClockKeys[index] = key;
	unit->ClockRates[index] = 0;
	unit->ClockProbes++;

	unit->ClockProbeValid[index] = Audio_ReadClockSourceRate( unit, &unit->Clock, &unit->ClockRates[index] );

	unit->ClockOriginalSourceRate = unit->ClockRates[index];

	return ( unit->ClockProbeValid[index] );
}

// --

static U32
Audio_SelectClockFallback( struct AudioUnit *unit, U32 current, U32 capacity, U32 interval )
{
	const struct AudioClockRange *range;

	U32 lowest;
	U32 highest;
	U32 low;
	U32 high;
	U32 rate;
	U32 remainder;
	U32 distance;
	U32 closest;
	U32 selected;
	U32 index;
	U64 aligned;

	lowest = ( 1000000U + interval - 1 ) / interval;
	highest = MIN( (U64) capacity * 1000000U / interval, (U64) ~0U );
	selected = 0;
	closest = ~0U;

	for( index = 0; index < unit->ClockRangeCount; index++ )
	{
		range = & unit->ClockRanges[index];
		low = MAX( lowest, range->Minimum );
		high = MIN( highest, range->Maximum );

		if ( low > high )
		{
			continue;
		}

		if ( range->Resolution )
		{
			aligned = range->Minimum + ( ( (U64) low - range->Minimum + range->Resolution - 1 ) /
				range->Resolution ) * range->Resolution;

			if ( aligned > high )
			{
				continue;
			}

			low = aligned;
			high -= ( high - range->Minimum ) % range->Resolution;
		}

		if ( ( low < lowest ) || ( low > high ) )
		{
			continue;
		}

		rate = MAX( low, MIN( current, high ) );

		if ( range->Resolution )
		{
			remainder = ( rate - low ) % range->Resolution;
			rate -= remainder;

			if ( ( remainder > range->Resolution - remainder ) && ( high - rate >= range->Resolution ) )
			{
				rate += range->Resolution;
			}
		}

		distance = MAX( rate, current ) - MIN( rate, current );

		if ( distance < closest )
		{
			selected = rate;
			closest = distance;
		}
	}

	return ( selected );
}

// --

static U32
Audio_SelectClockRate( struct AudioUnit *unit, U32 preferred, U32 capacity, U32 interval )
{
	U32 rate;

	rate = Audio_ClockEffectiveRate( unit, unit->ClockOriginalSourceRate );

	if ( ( preferred ) && ( preferred != rate ) )
	{
		unit->Format.SampleRate = rate;

		Audio_ClockRanges( unit );

		rate = Audio_ClockSupportsRate( unit, preferred ) ? preferred : 0;
	}

	if ( ( Audio_AlternateRate( unit, rate ) ) && ( (U64) rate * interval >= 1000000U ) &&
		( (U64) rate * interval <= (U64) capacity * 1000000U ) )
	{
		return ( rate );
	}

	if ( ( preferred ) || ( ! unit->Clock.Writable ) )
	{
		return ( 0 );
	}

	Audio_ClockRanges( unit );

	return ( Audio_SelectClockFallback( unit, rate ? rate : 48000U, capacity, interval ) );
}

// --

SEC_CODE S32
Audio_Parse( struct AudioUnit *unit, U32 wanted, U8 alternate, U32 preferred )
{
struct USB2_Config_Desc *config;
struct AudioUAC4Format modern;

const U8 *data;
const U8 *format;
const U8 *descriptors;
U32 remaining;
U32 config_size;
U32 length;
U32 rate;
U32 packet;
U32 candidate_packet;
U32 speed;
U32 hcd;
U32 interval;
U32 transaction_capacity;
U32 transactions;
U32 stride;
U32 feedback_size;
U32 encoding;
U64 formats;
U64 format_code;
U16 control_bytes;
U16 auxiliary;
U16 format_tag;
U8 format_type;
U32 positions;
U32 signature;
U32 bytes;
U32 bits;
S32 uac2;
S32 uac3;
S32 uac4;
S32 clocked;
S32 badd;
S32 ehci;
S32 ohci;
U8 endpoint;
U8 descriptor_endpoint;
U8 alt;
U8 active;
U8 pcm;
U8 frequency;
U16 terminal;
U16 cluster;
U8 channels;
U8 logical_channels;
U8 channel_names;
U8 controls;
U8 endpoints;
U8 feedback;
U8 feedback_bytes;
U8 feedback_link;
U8 feedback_count;
U8 legacy_feedback;
U8 needs_feedback;
U8 implicit_address;
U8 implicit_source;
S32 explicit_feedback;
U8 lock_units;
U16 lock_delay;
const U8 *companion;


	config = (PTR) unit->StartMsg->ConfigDescriptors;

	if ( ( ! config ) || ( ! unit->StartMsg->Function ) )
	{
		return ( FALSE );
	}

	if ( USB2_Attr_Get( unit->StartMsg->Function->FKT_ID, USB2Tag_Attr_ConfigSize,
		& config_size, sizeof( config_size ) ) != sizeof( config_size ) )
	{
		AUDIO_TRACE( "could not query configuration descriptor size\n" );

		return ( FALSE );
	}

	if ( ( config_size < sizeof( *config ) ) || ( config->Length < sizeof( *config ) ) ||
		( config->DescriptorType != DSCTYPE_Configuration ) ||
		( LE_SWAP16( config->TotalLength ) != config_size ) )
	{
		AUDIO_TRACE( "invalid configuration descriptor, reported %lu bytes\n", config_size );

		return ( FALSE );
	}

	if ( ( USB2_Attr_Get( unit->StartMsg->Function->FKT_ID, USB2Tag_Attr_Speed,
		& speed, sizeof( speed ) ) != sizeof( speed ) ) ||
		( ( speed != USBSPEED_Full ) && ( speed != USBSPEED_High ) && ( speed != USBSPEED_Super ) ) )
	{
		AUDIO_TRACE( "could not query a supported USB speed\n" );

		return ( FALSE );
	}

	hcd = HCDTYPE_Last;

	if ( USB2_Attr_Get( unit->StartMsg->Function->FKT_ID, USB2Tag_Attr_HCDController, &hcd, sizeof( hcd ) ) != sizeof( hcd ) )
	{
		USB2_Attr_Get( unit->StartMsg->Function->FKT_ID, USB2Tag_Attr_HCDType, &hcd, sizeof( hcd ) );
	}

	ehci = ( hcd == HCDTYPE_EHCI ) || ( hcd == HCDTYPE_P5020 ) ||
		( hcd == HCDTYPE_P5040 ) || ( hcd == HCDTYPE_TABOR ) ||
		( ( hcd == HCDTYPE_SAM460 ) && ( speed == USBSPEED_High ) );
	ohci = ( hcd == HCDTYPE_OHCI ) || ( hcd == HCDTYPE_SAM440 ) || ( hcd == HCDTYPE_SAM460 );
	feedback_size = ( speed == USBSPEED_Super ) ? 8 : ( speed == USBSPEED_High ? 4 : 3 );
	data = unit->ParseNext ? unit->ParseNext : (PTR) config;
	remaining = config_size - ( data - (const U8 *) config );
	rate = 0;
	packet = 0;
	stride = 0;
	interval = 0;
	format = NULL;
	descriptors = NULL;
	cluster = 0;
	endpoint = 0;
	descriptor_endpoint = 0;
	alt = 0;
	active = FALSE;
	pcm = 0;
	bytes = 0;
	bits = 0;
	encoding = 0;
	formats = 0;
	format_code = 0;
	format_tag = 0;
	format_type = 0;
	control_bytes = 0;
	auxiliary = 0;
	positions = 0;
	signature = 0;
	controls = 0;
	channel_names = 0;
	frequency = FALSE;
	terminal = 0;
	channels = 0;
	logical_channels = 0;
	endpoints = 0;
	feedback = 0;
	feedback_bytes = 0;
	feedback_link = 0;
	feedback_count = 0;
	legacy_feedback = FALSE;
	needs_feedback = FALSE;
	implicit_address = 0;
	implicit_source = FALSE;
	lock_units = 0;
	lock_delay = 0;
	uac2 = unit->Protocol == AUDIO_PROTOCOL_UAC2;
	uac3 = unit->Protocol == AUDIO_PROTOCOL_UAC3;
	uac4 = unit->Protocol == AUDIO_PROTOCOL_UAC4;
	badd = ( uac3 ) && ( Audio_BADD_Function( unit, config_size ) );
	unit->BADD = badd;
	clocked = AUDIO_CLOCK_ENTITIES( unit );
	unit->ASRateCount = 0;

	for( ;; )
	{
		length = 0;

		if ( remaining )
		{
			length = data[0];

			if ( ( length < 2 ) || ( length > remaining ) )
			{
				return ( FALSE );
			}
		}

		if ( ( ! remaining ) || ( ( data[1] == DSCTYPE_Interface ) &&
			( length >= sizeof( struct USB2_Interface_Desc ) ) ) )
		{
			if ( ( uac4 ) && ( active ) && ( endpoint ) &&
				( Audio_UAC4Format( unit, config_size, descriptors, data, alt, endpoint, &modern ) ) )
			{
				format = descriptors;
				pcm = modern.PCM;
				bytes = modern.Bytes;
				bits = modern.Bits;
				format_code = modern.FormatCode;
				control_bytes = modern.ControlBytes;
				auxiliary = modern.AuxiliaryProtocols;
				terminal = modern.Terminal;
				channels = modern.Channels;
				positions = modern.PositionMask;
				signature = modern.ClusterSignature;
				controls = modern.Controls;
				lock_units = modern.StartUnits <= 2 ? modern.StartUnits : 0;
				lock_delay = modern.StartDelay;
				unit->ASRateCount = modern.RateCount;

				CopyMem( modern.Rates, unit->ASRates, modern.RateCount * sizeof( modern.Rates[0] ) );
			}

			if ( ( uac2 ) || ( ( uac3 ) && ( ! badd ) ) )
			{
				pcm = 0;

				if ( ( uac2 ) && ( format_type == 3 ) && ( formats ) && ( ! ( formats & ( formats - 1 ) ) ) )
				{
					pcm = 7;
					format_code = formats;
					channels = 2;
				}
				else if ( ( ! uac2 ) || ( format_type == 1 ) )
				{
					for( pcm = 1; pcm <= 5; pcm++ )
					{
						if ( ( formats & ( 1U << ( pcm - 1 ) ) ) &&
							( ( ! unit->FormatPreference ) || ( unit->FormatPreference == ( 1U << ( pcm - 1 ) ) ) ) &&
							( Audio_StreamEncoding( pcm, bytes, bits ) ) &&
							( ( ! wanted ) || ( wanted == AUDIO_ENCODING_INTEGER_DEFAULT ?
							  pcm <= 2 : wanted == Audio_StreamEncoding( pcm, bytes, bits ) ) ) )
						{
							format_code = 1U << ( pcm - 1 );
							break;
						}
					}

					if ( pcm > 5 )
					{
						pcm = 0;
					}
				}
			}

			if ( ( uac3 ) && ( ! badd ) && ( active ) && ( pcm ) && ( format ) && ( endpoint ) )
			{
				channels = Audio_UAC3Channels( unit, config_size, cluster );
			}

			encoding = Audio_StreamEncoding( pcm, bytes, bits );

			logical_channels = channels;

			if ( pcm == 7 )
			{
				channels = 2;
			}

			if ( ( auxiliary ) || ( ( uac4 ) && ( encoding ) && ( wanted == AUDIO_ENCODING_USB_PACKETS ) ) )
			{
				encoding = encoding ? AUDIO_ENCODING_USB_PACKETS : 0;
			}
			else if ( ( format ) && ( ( ( ! clocked ) && ( ! badd ) && ( format_tag == 0x1001 || format_tag == 0x1002 ) ) ||
				( ( uac2 ) && ( format_type == 2 ) && ( formats ) && ( ! ( formats & ( formats - 1 ) ) ) ) ) )
			{
				format_code = clocked ? formats : format_tag;
				encoding = AUDIO_ENCODING_USB_PACKETS;
				bytes = 1;
				bits = 8;
				channels = 1;
			}

			explicit_feedback = ( feedback_count == 1 ) && ( ( feedback ^ endpoint ) & EPADR_Dir_Mask ) &&
				( ( ! legacy_feedback ) || ( feedback_link == feedback ) ) &&
				( ( ! feedback_link ) || ( feedback_link == feedback ) );

			if ( ( active ) && ( needs_feedback ) && ( ! explicit_feedback ) && ( ! ( endpoint & EPADR_Dir_Mask ) ) )
			{
				implicit_address = clocked ? EPADR_Dir_Mask : feedback_link;
			}

			if ( ( ! ( endpoint & EPADR_Dir_Mask ) ) && ( lock_units ) && ( lock_delay ) &&
				( ( encoding == AUDIO_ENCODING_DSD_LE64 ) || ( encoding == AUDIO_ENCODING_IEC61937_LE16 ) ) )
			{
				encoding = 0;
			}

			if ( ( encoding == AUDIO_ENCODING_IEC61937_LE16 ) && ( lock_units == 2 ) && ( lock_delay ) )
			{
				encoding = 0;
			}

			if ( ( active ) && ( encoding ) && ( ( ! wanted ) || ( wanted == encoding ) ||
				  ( ( wanted == AUDIO_ENCODING_INTEGER_DEFAULT ) && ( AudioPCM_SampleBytes( encoding ) ) ) ) &&
				( format ) && ( endpoint ) && ( channels ) &&
				( ( ! unit->FormatPreference ) || ( unit->FormatPreference == format_code ) ) &&
				( ( ! unit->ImplicitFilter ) || ( endpoint & EPADR_Dir_Mask ) ) &&
				( ( encoding != AUDIO_ENCODING_USB_PACKETS ) ||
				  ( ( ! unit->ImplicitFilter ) && ( ! implicit_address ) ) ) &&
				( ( ! needs_feedback ) || ( explicit_feedback ) ||
				  ( ( implicit_address & EPADR_Dir_Mask ) &&
				    ( Audio_ImplicitAvailable( unit, config_size, implicit_address ) ) ) ) )
			{
				if ( clocked )
				{
					rate = 0;
					unit->ClockRangeCount = 0;

					if ( Audio_ProbeClock( unit, config_size, terminal, endpoint ) )
					{
						if ( packet > ( control_bytes ? 4U : 0U ) )
						{
							rate = Audio_SelectClockRate( unit, preferred,
								encoding == AUDIO_ENCODING_USB_PACKETS ? ~0U :
									( packet - ( control_bytes ? 4 : 0 ) ) / ( channels * bytes ), interval );
						}
					}
				}
				else if ( badd )
				{
					rate = ( ! preferred || preferred == AUDIO_BADD_RATE ) ? AUDIO_BADD_RATE : 0;
				}
				else
				{
					rate = Audio_SelectRate( format, packet, interval, encoding == AUDIO_ENCODING_USB_PACKETS ? 8 : 7, frequency, FALSE, preferred );
				}

				if ( ( rate ) && ( ( ! unit->ImplicitFilter ) ||
					( Audio_ImplicitMatches( unit->ImplicitFilter, &unit->Clock, endpoint, implicit_source ) ) ) )
				{
					unit->ParseNext = data;

					break;
				}
			}

			rate = 0;

			if ( ! remaining )
			{
				break;
			}

			active = ( data[2] == unit->InterfaceNr ) && ( data[3] ) && ( ( ! alternate ) || ( data[3] == alternate ) ) &&
				( data[5] == USBCLASS_Audio ) && ( data[6] == 0x02 ) && ( data[7] == unit->Protocol );
			alt = data[3];
			endpoints = data[4];
			descriptors = data + length;
			cluster = 0;
			unit->ASRateCount = 0;

			if ( active )
			{
				AUDIO_TRACE( "checking interface %lu alt %lu, %lu endpoint(s)\n",
					(U32) unit->InterfaceNr, (U32) alt, (U32) data[4] );
			}

			packet = 0;
			stride = 0;
			interval = 0;
			format = NULL;
			endpoint = 0;
			descriptor_endpoint = 0;
			pcm = 0;
			formats = 0;
			format_code = 0;
			format_tag = 0;
			format_type = 0;
			control_bytes = 0;
			auxiliary = 0;
			positions = 0;
			signature = 0;
			controls = 0;
			channel_names = 0;
			bytes = 0;
			bits = 0;
			frequency = FALSE;
			terminal = 0;
			channels = 0;
			feedback = 0;
			feedback_bytes = 0;
			feedback_link = 0;
			feedback_count = 0;
			legacy_feedback = FALSE;
			needs_feedback = FALSE;
			implicit_address = 0;
			implicit_source = FALSE;
			lock_units = 0;
			lock_delay = 0;
		}
		else if ( ( active ) && ( ! badd ) && ( ! uac4 ) && ( data[1] == 0x24 ) && ( length >= 4 ) )
		{
			if ( uac3 )
			{
				if ( ( data[2] == 1 ) && ( length >= 23 ) && ( ! data[20] ) && ( ! data[21] ) && ( ! data[22] ) )
				{
					terminal = data[3];
					controls = data[4];
					cluster = data[8] | ( (U16) data[9] << 8 );
					formats = (U64) data[10] | ( (U64) data[11] << 8 ) | ( (U64) data[12] << 16 ) |
						( (U64) data[13] << 24 ) | ( (U64) data[14] << 32 ) | ( (U64) data[15] << 40 ) |
						( (U64) data[16] << 48 ) | ( (U64) data[17] << 56 );
					format = data;
					bytes = data[18];
					bits = data[19];
				}
				else if ( data[2] == 2 )
				{
					if ( ( length != 11 ) || ( unit->ASRateCount == AUDIO_CLOCK_RANGE_LIMIT ) )
					{
						return ( FALSE );
					}

					unit->ASRates[unit->ASRateCount].Minimum = (U32) data[3] | ( (U32) data[4] << 8 ) |
						( (U32) data[5] << 16 ) | ( (U32) data[6] << 24 );
					unit->ASRates[unit->ASRateCount].Maximum = (U32) data[7] | ( (U32) data[8] << 8 ) |
						( (U32) data[9] << 16 ) | ( (U32) data[10] << 24 );
					unit->ASRateCount++;
				}
			}
			else if ( uac2 )
			{
				if ( ( data[2] == 0x01 ) && ( length >= 16 ) )
				{
					terminal = data[3];
					controls = data[4];
					channels = data[10];
					positions = (U32) data[11] | ( (U32) data[12] << 8 ) |
						( (U32) data[13] << 16 ) | ( (U32) data[14] << 24 );
					channel_names = data[15];
					format_type = data[5];
					formats = ( ( format_type >= 1 ) && ( format_type <= 3 ) ) ? (U32) data[6] | ( (U32) data[7] << 8 ) |
						( (U32) data[8] << 16 ) | ( (U32) data[9] << 24 ) : 0;
				}
				else if ( ( data[2] == 0x02 ) && ( length == 8 ) && ( data[3] == 2 ) && ( format_type == 2 ) )
				{
					format = data;
				}
				else if ( ( data[2] == 0x02 ) && ( length >= 6 ) &&
					( ( data[3] == 1 ) || ( data[3] == 3 ) ) && ( data[3] == format_type ) )
				{
					format = data;
					bytes = data[4];
					bits = data[5];
				}
			}
			else if ( ( data[2] == 0x01 ) && ( length >= 7 ) )
			{
				format_tag = data[5] | ( (U16) data[6] << 8 );
				format_code = format_tag;
				pcm = ( format_tag <= 5 ) ? format_tag :
					( ( format_tag >= 0x2001 && format_tag <= 0x2006 ) ? 7 : 0 );
				terminal = data[3];
			}
			else if ( ( data[2] == 0x02 ) && ( length >= 12 ) && ( data[3] == 2 ) &&
				( format_tag == 0x1001 || format_tag == 0x1002 ) &&
				( length >= 9U + 3U * ( data[8] ? data[8] : 2 ) ) )
			{
				format = data;
			}
			else if ( ( data[2] == 0x02 ) && ( length >= 11 ) &&
				( ( data[3] == 1 && pcm != 7 ) || ( data[3] == 3 && pcm == 7 ) ) && ( data[4] >= 1 ) &&
				( length >= 8U + 3U * ( data[7] ? data[7] : 2 ) ) )
			{
				format = data;
				channels = data[4];
				bytes = data[5];
				bits = data[6];
			}
		}
		else if ( ( active ) && ( data[1] == DSCTYPE_EndPoint ) )
		{
			S32 fixed_packet;
			S32 no_feedback;
			S32 legacy_sync;
			U8 sync;

			descriptor_endpoint = ( length >= 3 ) ? data[2] : 0;
			legacy_sync = ( ! clocked ) && ( ! badd ) && ( length >= 9 ) && ( data[3] == 1 ) &&
				( data[7] ) && ( ! data[8] );

			if ( ( length >= 7 ) && ( data[2] & 0x0f ) &&
				( ( ( data[3] & 0x33 ) == 0x11 ) || ( legacy_sync ) ) &&
				( data[6] >= 1 ) && ( data[6] <= 8 ) &&
				( ! data[5] ) && ( data[4] == feedback_size ) &&
				( ( speed != USBSPEED_Super ) ||
				  ( ( remaining - length >= 6 ) && ( data[length] == 6 ) && ( data[length + 1] == 0x30 ) &&
				    ( ! data[length + 2] ) && ( ! data[length + 3] ) &&
				    ( data[length + 4] == feedback_size ) && ( ! data[length + 5] ) ) ) )
			{
				feedback = data[2];
				feedback_bytes = data[4];
				feedback_count++;
				legacy_feedback = legacy_sync;

				data += length;
				remaining -= length;

				continue;
			}

			if ( ( ! endpoint ) && ( length >= ( ( clocked || badd ) ? 7U : 9U ) ) &&
				( data[2] & 0x0f ) && ( data[6] >= 1 ) && ( data[6] <= 8 ) &&
				( ( ( data[3] & 0x33 ) == EPATT_Type_Isochronous ) ||
				  ( ( data[2] & EPADR_Dir_Mask ) && ( ( data[3] & 0x33 ) == 0x21 ) ) ) )
			{
				sync = data[3] & 0x0c;
				no_feedback = ( clocked || badd ) ? ( endpoints == 1 ) : ( ! data[8] );
				candidate_packet = (U32) data[4] | ( (U32) data[5] << 8 );
				transactions = ( candidate_packet >> 11 ) & 3;
				candidate_packet &= 0x7ff;
				transaction_capacity = candidate_packet * ( transactions + 1 );

				companion = data + length;

				if ( speed == USBSPEED_Super )
				{
					transaction_capacity = USB2_SSIsoCapacity( companion, remaining - length, candidate_packet );
				}

				// Some full-speed outputs omit the sync type and use fixed-size packets.
				fixed_packet = FALSE;

				if ( ( ! clocked ) && ( ! badd ) && ( ! sync ) && ( speed == USBSPEED_Full ) &&
					( data[6] == 1 ) && ( format ) && ( format[3] != 2 ) && ( format[7] == 1 ) )
				{
					fixed_packet = ( Audio_Rate24( format + 8 ) * format[4] * format[5] == candidate_packet * 1000U );
				}

				if ( ( candidate_packet ) && ( transaction_capacity ) && ( transactions <= 2 ) &&
					( ( ( speed == USBSPEED_High ) && ( candidate_packet <= 1024 ) ) ||
					  ( ( speed == USBSPEED_Super ) && ( candidate_packet <= 1024 ) && ( ! transactions ) ) ||
					  ( ( speed == USBSPEED_Full ) && ( candidate_packet <= 1023 ) && ( ! transactions ) ) ) &&
					( ( data[2] & EPADR_Dir_Mask ) ||
					  ( ( sync == 0x04 ) || ( ( no_feedback ) && ( ( sync >= 0x08 ) || ( fixed_packet ) ) ) ) ) )
				{
					endpoint = data[2];
					implicit_source = ( data[3] & 0x30 ) == 0x20;
					packet = transaction_capacity;
					stride = candidate_packet * ( transactions + 1 );

					if ( ( speed == USBSPEED_Super ) && ( companion[2] ) )
					{
						stride = transaction_capacity;
					}
					interval = ( speed == USBSPEED_Full ? 1000U : 125U ) << ( data[6] - 1 );
					needs_feedback = ( endpoint & EPADR_Dir_Mask ) ? ( sync == 0x08 ) : ( sync == 0x04 );
					feedback_link = ( needs_feedback && ! clocked && ! badd ) ? data[8] : 0;

					if ( ( badd ) && ( interval == 1000U ) )
					{
						Audio_BADD_Format( transaction_capacity, &channels, &bytes );

						pcm = 1;
						bits = bytes * 8;
						format = data;
					}
				}
			}
		}
		else if ( ( active ) && ( ! badd ) && ( endpoint ) && ( descriptor_endpoint == endpoint ) &&
			( data[1] == 0x25 ) && ( length >= 4 ) && ( data[2] == 0x01 ) )
		{
			frequency = ( ! clocked ) && ( data[3] & 1 );

			if ( ( uac3 ) && ( length >= 10 ) )
			{
				lock_units = data[7];
				lock_delay = data[8] | ( (U16) data[9] << 8 );
			}
			else if ( ( ! uac3 ) && ( ! uac4 ) && ( length >= ( uac2 ? 8U : 7U ) ) )
			{
				lock_units = data[uac2 ? 5 : 4];
				lock_delay = (U16) data[uac2 ? 6 : 5] | ( (U16) data[uac2 ? 7 : 6] << 8 );
			}
		}

		data += length;
		remaining -= length;
	}

	if ( ! rate )
	{
		return ( FALSE );
	}

	unit->AltNr = alt;
	unit->EndPoint = endpoint;
	unit->FeedbackEndpoint = ( ( needs_feedback ) && ( explicit_feedback ) ) ? feedback : 0;
	unit->FeedbackBytes = ( ( needs_feedback ) && ( explicit_feedback ) ) ? feedback_bytes : 0;
	unit->ImplicitAddress = implicit_address;
	unit->ImplicitSource = implicit_source;
	unit->PacketBytes = stride;
	unit->Controller = hcd;
	unit->IntervalUS = interval;
	unit->LockDelayUnits = lock_units;
	unit->LockDelay = lock_delay;
	// Give EHCI a full preview write of lead when linking a playback continuation.
	unit->PacketCount = MAX( 1U, MIN( ( hcd == HCDTYPE_XHCI ) ? AUDIO_XHCI_PACKET_COUNT : AUDIO_PACKET_COUNT,
		( ( ( endpoint & EPADR_Dir_Mask ) || ( ( ehci ) && ( speed == USBSPEED_Full ) ) ) ?
			AUDIO_BATCH_US : AUDIO_WRITE_BATCH_US ) / interval ) );
	if ( ( speed == USBSPEED_Super ) && ( packet > 4096 ) )
	{
		unit->PacketCount = MIN( unit->PacketCount, 64U );
	}

	unit->ReadSlots = ( ohci || ehci ) ? AUDIO_USB_REQUESTS : 1;
	unit->SingleSplitRate = 0;
	unit->GainEntity = 0;
	unit->GainValid = FALSE;
	unit->MuteEntity = 0;
	unit->MuteWritable = FALSE;
	unit->ChannelControlInterface = 0;
	unit->AutomaticGainWritable = 0;

	unit->InputGainWritable = 0;

	unit->ChannelMuteWritable = 0;
	unit->ChannelGainWritable = 0;
	unit->AutomaticGainEntity[0] = 0;
	unit->InputGainEntity[0] = 0;

	for( transactions = 0; transactions < AUDIO_UAC2_PCM_CHANNELS; transactions++ )
	{
		unit->ChannelMuteEntity[transactions] = 0;
		unit->ChannelGainEntity[transactions] = 0;
		unit->AutomaticGainEntity[transactions + 1] = 0;
		unit->InputGainEntity[transactions + 1] = 0;
	}

	unit->FrequencyControl = frequency;
	unit->RateIndex = ( format[3] == 2 && encoding == AUDIO_ENCODING_USB_PACKETS ) ? 8 : 7;
	unit->RateDescriptor = ( clocked || badd ) ? NULL : format;
	unit->Format.Encoding = encoding;
	unit->Format.SampleRate = rate;
	unit->Format.Channels = channels;
	unit->Format.BitsPerSample = bits;
	unit->Format.PacketBytes = packet;
	unit->Format.VendorID = unit->StartMsg->VendorID;
	unit->Format.DeviceID = unit->StartMsg->DeviceID;

	unit->TerminalLink = terminal;
	unit->StreamFormats = formats;
	unit->StreamFormatCode = format_code;
	unit->ControlBytes = control_bytes;
	unit->AuxiliaryProtocols = auxiliary;
	unit->StreamControls = controls;
	unit->Layout.Channels = logical_channels ? logical_channels : channels;
	unit->Layout.PositionMask = positions;
	unit->ClusterSignature = signature;
	unit->Layout.NamesStringIndex = channel_names;

	if ( ( ! badd ) && ( ! uac4 ) )
	{
		Audio_FindGain( unit, config_size );
	}

	if ( ( encoding != AUDIO_ENCODING_USB_PACKETS ) && ( ! preferred ) && ( ! clocked ) && ( ! badd ) && ( ! ( endpoint & EPADR_Dir_Mask ) ) && ( ehci ) && ( speed == USBSPEED_Full ) && ( frequency ) &&
		( (U64) rate * interval > (U64) ( AUDIO_SPLIT_PAYLOAD / ( channels * bytes ) ) * 1000000U ) )
	{
		// A single start-split avoids needing a second microframe to deliver the packet.
		unit->SingleSplitRate = Audio_SelectRate( format, MIN( packet, AUDIO_SPLIT_PAYLOAD ),
			interval, 7, frequency, TRUE, 0 );
	}

	return ( TRUE );
}

// --

static S32
Audio_ProbeEncoding( struct AudioUnit *probe, U32 encoding, U8 alternate, U32 rate, U8 direction )
{
	probe->ParseNext = NULL;

	while( Audio_Parse( probe, encoding, alternate, rate ) )
	{
		if ( ( probe->EndPoint & EPADR_Dir_Mask ) == direction )
		{
			return ( TRUE );
		}
	}

	return ( FALSE );
}

// --

SEC_CODE U32
Audio_ProbeEncodings( struct AudioUnit *unit )
{
	struct AudioUnit *probe;

	U32 encoding;
	U32 flags;
	U8 direction;

	flags = AUDIO_ENDPOINT_ENCODING_BIT( unit->Format.Encoding );
	direction = unit->EndPoint & EPADR_Dir_Mask;

	probe = AllocVecTags( sizeof( *probe ), TAG_END );

	if ( ! probe )
	{
		return ( flags );
	}

	CopyMem( unit, probe, sizeof( *probe ) );

	probe->ClockProbes = 0;

	// Examine descriptors without switching the live alternate or clock.
	for( encoding = AUDIO_ENCODING_PCM_S16LE; encoding <= AUDIO_ENCODING_USB_PACKETS; encoding++ )
	{
		if ( flags & AUDIO_ENDPOINT_ENCODING_BIT( encoding ) )
		{
			continue;
		}

		if ( Audio_ProbeEncoding( probe, encoding, 0, 0, direction ) )
		{
			flags |= AUDIO_ENDPOINT_ENCODING_BIT( encoding );
		}
	}

	FreeVec( probe );

	return ( flags );
}

// --

SEC_CODE U32
Audio_EncodingOptions( struct AudioUnit *unit, U32 encoding, U8 alternate, U32 rate )
{
	struct AudioUnit *probe;

	U32 options;
	U8 direction;

	probe = AllocVecTags( sizeof( *probe ), TAG_END );

	if ( ! probe )
	{
		return ( 0 );
	}

	CopyMem( unit, probe, sizeof( *probe ) );

	probe->ClockProbes = 0;
	direction = ( unit->Endpoint.Direction == AUDIO_ENDPOINT_INPUT ) ? EPADR_Dir_Mask : 0;
	options = 0;

	if ( ( rate ) && ( Audio_ProbeEncoding( probe, encoding, alternate, rate, direction ) ) )
	{
		options |= AUDIO_ENCODING_AT_PREFERRED_RATE;
	}

	if ( Audio_ProbeEncoding( probe, encoding, alternate, 0, direction ) )
	{
		options |= AUDIO_ENCODING_AT_ANY_RATE;
	}

	FreeVec( probe );

	return ( options );
}

// --
