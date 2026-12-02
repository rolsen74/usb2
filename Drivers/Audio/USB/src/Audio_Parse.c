/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"

// --

#define AUDIO_SPLIT_PAYLOAD 188U

static U32
Audio_Rate24( const U8 *data )
{
	return ( (U32) data[0] | ( (U32) data[1] << 8 ) | ( (U32) data[2] << 16 ) );
}

static U32
Audio_Encoding( U8 pcm, U32 bytes, U32 bits )
{
	if ( pcm == 2 )
	{
		return ( ( ( bytes == 1 ) && ( bits == 8 ) ) ? AUDIO_ENCODING_PCM_U8 : 0 );
	}

	if ( pcm != 1 )
	{
		return ( 0 );
	}

	switch( bytes )
	{
		case 1: return ( bits == 8 ? AUDIO_ENCODING_PCM_S8 : 0 );
		case 2: return ( bits == 16 ? AUDIO_ENCODING_PCM_S16LE : 0 );
		case 3: return ( bits == 24 ? AUDIO_ENCODING_PCM_S24LE : 0 );
		case 4:
		{
			if ( bits == 24 )
			{
				return ( AUDIO_ENCODING_PCM_S24_IN_32LE );
			}

			return ( bits == 32 ? AUDIO_ENCODING_PCM_S32LE : 0 );
		}
	}

	return ( 0 );
}

// --

static U32
Audio_SelectRate( const U8 *format, U32 capacity, U32 interval, U8 frequency, S32 highest, U32 preferred )
{
	U32 limit;
	U32 rate;
	U32 low;
	U32 high;
	U32 count;
	U32 index;
	U32 selected;

	count = format[7];
	limit = (U64) ( capacity / ( format[4] * format[5] ) ) * 1000000U / interval;

	if ( ! count )
	{
		low = Audio_Rate24( format + 8 );

		high = Audio_Rate24( format + 11 );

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
		rate = Audio_Rate24( format + 8 + 3 * index );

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

	if ( ( unit->Protocol != AUDIO_PROTOCOL_UAC2 ) && ( ! unit->FrequencyControl ) )
	{
		return ( sample_rate == unit->Format.SampleRate );
	}

	samples = (U64) sample_rate * unit->IntervalUS;

	if ( ( samples < 1000000U ) ||
		( samples > (U64) ( unit->PacketBytes / ( AudioPCM_FrameBytes( & unit->Format ) ) ) * 1000000U ) )
	{
		return ( FALSE );
	}

	if ( unit->Protocol == AUDIO_PROTOCOL_UAC2 )
	{
		return ( Audio_ClockSupportsRate( unit, sample_rate ) );
	}

	format = unit->RateDescriptor;
	count = format[7];

	if ( ! count )
	{
		return ( ( sample_rate >= Audio_Rate24( format + 8 ) ) &&
			( sample_rate <= Audio_Rate24( format + 11 ) ) );
	}

	for( index = 0; index < count; index++ )
	{
		if ( sample_rate == Audio_Rate24( format + 8 + 3 * index ) )
		{
			return ( TRUE );
		}
	}

	return ( FALSE );
}

// --

SEC_CODE void
Audio_EndpointRates( struct AudioUnit *unit )
{
	struct AudioEndpoint *endpoint;

	const U8 *format;
	U32 count;
	U32 index;
	U32 rate;
	U32 limit;

	endpoint = & unit->Endpoint;
	format = unit->RateDescriptor;

	if ( unit->Protocol == AUDIO_PROTOCOL_UAC2 )
	{
		Audio_ClockEndpointRates( unit );

		return;
	}

	if ( ! unit->FrequencyControl )
	{
		endpoint->Rates[0] = unit->Format.SampleRate;
		endpoint->RateCount = 1;

		return;
	}

	count = MIN( format[7], AUDIO_ENDPOINT_MAX_RATES );

	if ( ! count )
	{
		limit = (U64) ( unit->PacketBytes / ( AudioPCM_FrameBytes( & unit->Format ) ) ) * 1000000U / unit->IntervalUS;

		endpoint->MinimumRate = Audio_Rate24( format + 8 );

		endpoint->MinimumRate = MAX( endpoint->MinimumRate, ( 1000000U + unit->IntervalUS - 1 ) / unit->IntervalUS );

		endpoint->MaximumRate = Audio_Rate24( format + 11 );

		endpoint->MaximumRate = MIN( endpoint->MaximumRate, limit );

		return;
	}

	for( index = 0; index < count; index++ )
	{
		rate = Audio_Rate24( format + 8 + 3 * index );

		if ( Audio_Rate_Valid( unit, rate ) )
		{
			endpoint->Rates[endpoint->RateCount++] = rate;
		}
	}
}

// --

static S32
Audio_ProbeClock( struct AudioUnit *unit, U32 config_size, U8 terminal, U8 endpoint )
{
	U32 index;
	U16 key;

	if ( ! Audio_FindClock( unit, config_size, terminal, endpoint, &unit->Clock ) )
	{
		return ( FALSE );
	}

	key = ( (U16) unit->Clock.Interface << 8 ) | unit->Clock.Entity;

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
	highest = (U64) capacity * 1000000U / interval;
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

	if ( ( (U64) rate * interval >= 1000000U ) &&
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

const U8 *data;
const U8 *format;
U32 remaining;
U32 config_size;
U32 length;
U32 rate;
U32 packet;
U32 candidate_packet;
U32 speed;
U32 hcd;
U32 interval;
U32 transactions;
U32 encoding;
U32 bytes;
U32 bits;
S32 uac2;
S32 ehci;
S32 ohci;
U8 endpoint;
U8 descriptor_endpoint;
U8 alt;
U8 active;
U8 pcm;
U8 frequency;
U8 terminal;
U8 channels;
U8 endpoints;
U8 feedback;
U8 feedback_bytes;
U8 feedback_link;
U8 feedback_count;
U8 legacy_feedback;
U8 asynchronous;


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
		( ( speed != USBSPEED_Full ) && ( speed != USBSPEED_High ) ) )
	{
		AUDIO_TRACE( "could not query a supported USB speed\n" );

		return ( FALSE );
	}

	hcd = HCDTYPE_Last;

	USB2_Attr_Get( unit->StartMsg->Function->FKT_ID, USB2Tag_Attr_HCDType, & hcd, sizeof( hcd ) );

	ehci = ( hcd == HCDTYPE_EHCI ) || ( hcd == HCDTYPE_P5020 ) ||
		( hcd == HCDTYPE_P5040 ) || ( hcd == HCDTYPE_TABOR ) ||
		( ( hcd == HCDTYPE_SAM460 ) && ( speed == USBSPEED_High ) );
	ohci = ( hcd == HCDTYPE_OHCI ) || ( hcd == HCDTYPE_SAM440 ) || ( hcd == HCDTYPE_SAM460 );
	data = unit->ParseNext ? unit->ParseNext : (PTR) config;
	remaining = config_size - ( data - (const U8 *) config );
	rate = 0;
	packet = 0;
	interval = 0;
	format = NULL;
	endpoint = 0;
	descriptor_endpoint = 0;
	alt = 0;
	active = FALSE;
	pcm = 0;
	bytes = 0;
	bits = 0;
	encoding = 0;
	frequency = FALSE;
	terminal = 0;
	channels = 0;
	endpoints = 0;
	feedback = 0;
	feedback_bytes = 0;
	feedback_link = 0;
	feedback_count = 0;
	legacy_feedback = FALSE;
	asynchronous = FALSE;
	uac2 = ( unit->Protocol == AUDIO_PROTOCOL_UAC2 );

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
			encoding = Audio_Encoding( pcm, bytes, bits );

			if ( ( active ) && ( encoding ) && ( ( ! wanted ) || ( wanted == encoding ) ) &&
				( format ) && ( endpoint ) && ( channels ) &&
				( ( channels <= 2 ) || ( endpoint & EPADR_Dir_Mask ) ) &&
				( ( ! asynchronous ) || ( ( feedback_count == 1 ) &&
					( ( ! legacy_feedback ) || ( feedback_link == feedback ) ) &&
					( ( ! feedback_link ) || ( feedback_link == feedback ) ) ) ) )
			{
				if ( uac2 )
				{
					rate = 0;
					unit->ClockRangeCount = 0;

					if ( Audio_ProbeClock( unit, config_size, terminal, endpoint ) )
					{
						rate = Audio_SelectClockRate( unit, preferred, packet / ( channels * bytes ), interval );
					}
				}
				else
				{
					rate = Audio_SelectRate( format, packet, interval, frequency, FALSE, preferred );
				}

				if ( rate )
				{
					unit->ParseNext = data;

					break;
				}
			}

			if ( ! remaining )
			{
				break;
			}

			active = ( data[2] == unit->InterfaceNr ) && ( data[3] ) && ( ( ! alternate ) || ( data[3] == alternate ) ) &&
				( data[5] == USBCLASS_Audio ) && ( data[6] == 0x02 ) && ( data[7] == unit->Protocol );
			alt = data[3];
			endpoints = data[4];

			if ( active )
			{
				AUDIO_TRACE( "checking interface %lu alt %lu, %lu endpoint(s)\n",
					(U32) unit->InterfaceNr, (U32) alt, (U32) data[4] );
			}

			packet = 0;
			interval = 0;
			format = NULL;
			endpoint = 0;
			descriptor_endpoint = 0;
			pcm = 0;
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
			asynchronous = FALSE;
		}
		else if ( ( active ) && ( data[1] == 0x24 ) && ( length >= 4 ) )
		{
			if ( uac2 )
			{
				if ( ( data[2] == 0x01 ) && ( length >= 16 ) )
				{
					terminal = data[3];
					channels = data[10];
					if ( ( data[5] == 1 ) && ( ( data[6] == 1 ) || ( data[6] == 2 ) ) &&
						( ! data[7] ) && ( ! data[8] ) && ( ! data[9] ) && ( channels >= 1 ) && ( channels <= AUDIO_UAC2_PCM_CHANNELS ) )
					{
						pcm = data[6];
					}
				}
				else if ( ( data[2] == 0x02 ) && ( length >= 6 ) &&
					( data[3] == 1 ) )
				{
					format = data;
					bytes = data[4];
					bits = data[5];
				}
			}
			else if ( ( data[2] == 0x01 ) && ( length >= 7 ) )
			{
				pcm = data[6] ? 0 : data[5];
				terminal = data[3];
			}
			else if ( ( data[2] == 0x02 ) && ( length >= 11 ) &&
				( data[3] == 1 ) && ( data[4] >= 1 ) &&
				( ( data[4] <= 2 ) || ( ( data[4] == 4 ) && ( data[5] == 2 ) && ( data[6] == 16 ) &&
					( unit->StartMsg->VendorID == 0x1415 ) && ( unit->StartMsg->DeviceID == 0x2000 ) ) ) &&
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
			legacy_sync = ( ! uac2 ) && ( length >= 9 ) && ( data[3] == 1 ) &&
				( data[7] ) && ( ! data[8] );

			if ( ( length >= 7 ) && ( data[2] & EPADR_Dir_Mask ) && ( data[2] & 0x0f ) &&
				( ( ( data[3] & 0x33 ) == 0x11 ) || ( legacy_sync ) ) &&
				( data[6] >= 1 ) && ( data[6] <= 8 ) &&
				( ! data[5] ) && ( data[4] == ( speed == USBSPEED_High ? 4 : 3 ) ) )
			{
				feedback = data[2];
				feedback_bytes = data[4];
				feedback_count++;
				legacy_feedback = legacy_sync;

				data += length;
				remaining -= length;

				continue;
			}

			if ( ( ! endpoint ) && ( length >= ( uac2 ? 7U : 9U ) ) &&
				( data[2] & 0x0f ) && ( data[6] >= 1 ) && ( data[6] <= 8 ) &&
				( ( data[3] & 0x33 ) == EPATT_Type_Isochronous ) )
			{
				sync = data[3] & 0x0c;
				no_feedback = uac2 ? ( endpoints == 1 ) : ( ! data[8] );
				candidate_packet = (U32) data[4] | ( (U32) data[5] << 8 );
				transactions = ( candidate_packet >> 11 ) & 3;
				candidate_packet &= 0x7ff;

				// Some full-speed outputs omit the sync type and use fixed-size packets.
				fixed_packet = FALSE;

				if ( ( ! uac2 ) && ( ! sync ) && ( speed == USBSPEED_Full ) &&
					( data[6] == 1 ) && ( format ) && ( format[7] == 1 ) )
				{
					fixed_packet = ( Audio_Rate24( format + 8 ) * format[4] * format[5] == candidate_packet * 1000U );
				}

				if ( ( candidate_packet ) && ( transactions <= 2 ) &&
					( ( ( speed == USBSPEED_High ) && ( candidate_packet <= 1024 ) ) ||
					  ( ( speed == USBSPEED_Full ) && ( candidate_packet <= 1023 ) && ( ! transactions ) ) ) &&
					( ( data[2] & EPADR_Dir_Mask ) ||
					  ( sync == 0x04 ) ||
					  ( ( no_feedback ) && ( ( sync >= 0x08 ) || ( fixed_packet ) ) ) ) )
				{
					endpoint = data[2];
					packet = candidate_packet * ( transactions + 1 );
					interval = ( speed == USBSPEED_High ? 125U : 1000U ) << ( data[6] - 1 );
					asynchronous = ( ! ( endpoint & EPADR_Dir_Mask ) ) && ( sync == 0x04 );
					feedback_link = ( asynchronous && ! uac2 ) ? data[8] : 0;
				}
			}
		}
		else if ( ( ! uac2 ) && ( active ) && ( endpoint ) && ( descriptor_endpoint == endpoint ) &&
			( data[1] == 0x25 ) && ( length >= 4 ) && ( data[2] == 0x01 ) )
		{
			frequency = data[3] & 1;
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
	unit->FeedbackEndpoint = asynchronous ? feedback : 0;
	unit->FeedbackBytes = asynchronous ? feedback_bytes : 0;
	unit->PacketBytes = packet;
	unit->IntervalUS = interval;
	// Give EHCI a full preview write of lead when linking a playback continuation.
	unit->PacketCount = MAX( 1U, MIN( ( hcd == HCDTYPE_XHCI ) ? AUDIO_XHCI_PACKET_COUNT : AUDIO_PACKET_COUNT,
		( ( ( endpoint & EPADR_Dir_Mask ) || ( ( ehci ) && ( speed == USBSPEED_Full ) ) ) ?
			AUDIO_BATCH_US : AUDIO_WRITE_BATCH_US ) / interval ) );
	unit->ReadSlots = ( ohci || ehci ) ? AUDIO_USB_REQUESTS : 1;
	unit->SingleSplitRate = 0;
	unit->GainEntity = 0;
	unit->GainValid = FALSE;
	unit->MuteEntity = 0;
	unit->MuteWritable = FALSE;
	unit->ChannelControlInterface = 0;
	unit->AutomaticGainWritable = 0;
	unit->AutomaticGainEntity[0] = 0;
	unit->AutomaticGainEntity[1] = 0;
	unit->AutomaticGainEntity[2] = 0;
	unit->InputGainWritable = 0;
	unit->InputGainEntity[0] = 0;
	unit->InputGainEntity[1] = 0;
	unit->InputGainEntity[2] = 0;
	unit->ChannelMuteWritable = 0;
	unit->ChannelGainWritable = 0;
	unit->ChannelMuteEntity[0] = 0;
	unit->ChannelMuteEntity[1] = 0;
	unit->ChannelGainEntity[0] = 0;
	unit->ChannelGainEntity[1] = 0;
	unit->FrequencyControl = frequency;
	unit->RateDescriptor = uac2 ? NULL : format;
	unit->Format.Encoding = encoding;
	unit->Format.SampleRate = rate;
	unit->Format.Channels = channels;
	unit->Format.BitsPerSample = bits;
	unit->Format.PacketBytes = packet;
	unit->Format.VendorID = unit->StartMsg->VendorID;
	unit->Format.DeviceID = unit->StartMsg->DeviceID;

	unit->TerminalLink = terminal;

	Audio_FindGain( unit, config_size );

	if ( ( ! preferred ) && ( ! uac2 ) && ( ! ( endpoint & EPADR_Dir_Mask ) ) && ( ehci ) && ( speed == USBSPEED_Full ) && ( frequency ) &&
		( (U64) rate * interval > (U64) ( AUDIO_SPLIT_PAYLOAD / ( channels * bytes ) ) * 1000000U ) )
	{
		// A single start-split avoids needing a second microframe to deliver the packet.
		unit->SingleSplitRate = Audio_SelectRate( format, MIN( packet, AUDIO_SPLIT_PAYLOAD ),
			interval, frequency, TRUE, 0 );
	}

	return ( TRUE );
}

// --

static S32
Audio_ProbeEncoding( struct AudioUnit *probe, U32 encoding, U32 rate, U8 direction )
{
	probe->ParseNext = NULL;

	while( Audio_Parse( probe, encoding, 0, rate ) )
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
	for( encoding = AUDIO_ENCODING_PCM_S16LE; encoding <= AUDIO_ENCODING_PCM_S32LE; encoding++ )
	{
		if ( flags & AUDIO_ENDPOINT_ENCODING_BIT( encoding ) )
		{
			continue;
		}

		if ( Audio_ProbeEncoding( probe, encoding, 0, direction ) )
		{
			flags |= AUDIO_ENDPOINT_ENCODING_BIT( encoding );
		}
	}

	FreeVec( probe );

	return ( flags );
}

// --

SEC_CODE U32
Audio_EncodingOptions( struct AudioUnit *unit, U32 encoding, U32 rate )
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

	if ( ( rate ) && ( Audio_ProbeEncoding( probe, encoding, rate, direction ) ) )
	{
		options |= AUDIO_ENCODING_AT_PREFERRED_RATE;
	}

	if ( Audio_ProbeEncoding( probe, encoding, 0, direction ) )
	{
		options |= AUDIO_ENCODING_AT_ANY_RATE;
	}

	FreeVec( probe );

	return ( options );
}

// --
