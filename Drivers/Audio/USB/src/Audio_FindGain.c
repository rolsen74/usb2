
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"

// --

enum AudioCaptureRole
{
	CAPTURE_NONE,
	CAPTURE_INPUT,
	CAPTURE_OUTPUT,
	CAPTURE_FEATURE,
	CAPTURE_LINK,
	PLAYBACK_INPUT,
	PLAYBACK_OUTPUT
};

// --

enum AudioFeatureControl
{
	FEATURE_MUTE,
	FEATURE_VOLUME,
	FEATURE_AUTOMATIC_GAIN,
	FEATURE_INPUT_GAIN,
	FEATURE_STREAM_GAIN
};

struct AudioGainEntity
{
	const U8 *Descriptor;
	U32 ChannelMuteMask;
	U32 ChannelGainMask;
	U64 ChannelWritable;
	U32 AutomaticGainMask;
	U32 AutomaticGainWritable;
	U32 InputGainMask;
	U32 InputGainWritable;
	U8 Source;
	U8 VolumeChannel;
	U8 VolumeWritable;
	U8 MasterMute;
	U8 Input;
	U8 Output;
	U8 StreamingOutput;
	U8 CaptureRole;
	U8 CaptureChannels;
	U8 Seen;
};

// --

SEC_CODE static U32
CaptureMute( const struct AudioGainEntity *entities, U32 entity, U32 channels )
{
	U32 mute;
	U32 index;

	mute = 0;

	if ( ( ! channels ) || ( entities[entity].Seen != 1 ) || ( entities[entity].CaptureRole != CAPTURE_OUTPUT ) )
	{
		return ( 0 );
	}

	entity = entities[entity].Source;

	for ( index = 0; ( index < 255 ) && ( entity ); index++ )
	{
		if ( entities[entity].Seen != 1 )
		{
			break;
		}

		if ( entities[entity].CaptureRole == CAPTURE_INPUT )
		{
			return ( ( entities[entity].CaptureChannels == channels ) ? mute : 0 );
		}

		if ( entities[entity].CaptureRole == CAPTURE_FEATURE )
		{
			if ( ( entities[entity].CaptureChannels != channels ) || ( ( mute ) && ( entities[entity].MasterMute ) ) )
			{
				break;
			}

			if ( entities[entity].MasterMute )
			{
				mute = entity;
			}
		}
		else if ( entities[entity].CaptureRole != CAPTURE_LINK )
		{
			break;
		}

		entity = entities[entity].Source;
	}

	return ( 0 );
}

// --

SEC_CODE static S32
ChannelControlPath( const struct AudioGainEntity *entities, U32 entity, U32 streaming_input, U32 channels, U32 mask, enum AudioFeatureControl kind, U8 *feature )
{
	U32 idx;
	S32 valid;
	U32 controls;

	*feature = 0;
	valid = TRUE;

	for ( idx = 0; ( idx < 255 ) && ( entity ); idx++ )
	{
		if ( entities[entity].Seen != 1 )
		{
			break;
		}

		if ( ( entities[entity].CaptureRole == CAPTURE_INPUT ) || ( entities[entity].CaptureRole == PLAYBACK_INPUT ) )
		{
			if ( streaming_input )
			{
				if ( entity != streaming_input )
				{
					return ( 0 );
				}

				return ( valid ? 1 : -1 );
			}

			return ( ( valid ) && ( entities[entity].CaptureRole == CAPTURE_INPUT ) &&
				( entities[entity].CaptureChannels == channels ) );
		}

		if ( entities[entity].CaptureRole == CAPTURE_FEATURE )
		{
			valid &= entities[entity].CaptureChannels == channels;

			controls = kind == FEATURE_AUTOMATIC_GAIN ? entities[entity].AutomaticGainMask :
				kind == FEATURE_INPUT_GAIN ? entities[entity].InputGainMask :
				kind == FEATURE_VOLUME ? entities[entity].ChannelGainMask :
				kind == FEATURE_STREAM_GAIN ? ( entities[entity].VolumeChannel != 0 ) : entities[entity].ChannelMuteMask;

			if ( controls & mask )
			{
				valid &= ! *feature;
				*feature = entity;
			}
		}
		else if ( entities[entity].CaptureRole != CAPTURE_LINK )
		{
			break;
		}

		entity = entities[entity].Source;
	}

	return ( -1 );
}

// --

SEC_CODE static S32
MayReachEntity( const struct AudioGainEntity *entities, U8 source, U8 target )
{
	const U8 *desc;
	U8 queued[256];
	U8 visited[256];
	U32 count;
	U32 cursor;
	U32 offset;
	U32 pins;
	U32 idx;
	U8 entity;

	for ( idx = 0; idx < sizeof( visited ); idx++ )
	{
		visited[idx] = FALSE;
	}

	queued[0] = source;
	visited[source] = TRUE;
	count = 1;

	for ( cursor = 0; cursor < count; cursor++ )
	{
		entity = queued[cursor];
		desc = entities[entity].Descriptor;

		if ( ( ! entity ) || ( entity == target ) || ( entities[entity].Seen != 1 ) )
		{
			return ( TRUE );
		}

		// Follow signal sources only. A malformed or unknown unit may lead to the stream.
		switch ( desc[2] )
		{
			case 2: // Input Terminal
				continue;

			case 4: // Mixer Unit
			case 5: // Selector Unit
				offset = 5;
				break;

			case 6: // Feature Unit
			case 0x0d: // Sample Rate Converter
				offset = 4;
				break;

			case 7: // Effect Unit
				offset = 6;
				break;

			case 8: // Processing Unit
			case 9: // Extension Unit
				offset = 7;
				break;

			default:
				return ( TRUE );
		}

		if ( desc[0] <= offset )
		{
			return ( TRUE );
		}

		pins = ( ( offset == 5 ) || ( offset == 7 ) ) ? desc[offset - 1] : 1;

		if ( ( ! pins ) || ( pins > desc[0] - offset ) )
		{
			return ( TRUE );
		}

		for ( idx = 0; idx < pins; idx++ )
		{
			entity = desc[offset + idx];

			if ( ! visited[entity] )
			{
				visited[entity] = TRUE;
				queued[count++] = entity;
			}
		}
	}

	return ( FALSE );
}

// --

SEC_CODE static U8
ChannelControlEntity( const struct AudioGainEntity *entities, const struct AudioUnit *unit, U32 mask, enum AudioFeatureControl kind )
{
	U32 terminal;
	U32 output;
	U32 channels;
	S32 path;
	U8 feature;
	U8 selected;

	terminal = unit->TerminalLink;
	channels = unit->Format.Channels;
	selected = 0;

	if ( ( ! channels ) || ( entities[terminal].Seen != 1 ) )
	{
		return ( 0 );
	}

	if ( unit->EndPoint & EPADR_Dir_Mask )
	{
		if ( entities[terminal].CaptureRole == CAPTURE_OUTPUT )
		{
			path = ChannelControlPath( entities, entities[terminal].Source, 0, channels, mask, kind, &feature );

			return ( path == 1 ? feature : 0 );
		}

		return ( 0 );
	}

	if ( ( entities[terminal].CaptureRole != PLAYBACK_INPUT ) || ( entities[terminal].CaptureChannels != channels ) )
	{
		return ( 0 );
	}

	for ( output = 1; output < 256; output++ )
	{
		if ( ( ! entities[output].Output ) || ( entities[output].StreamingOutput ) )
		{
			continue;
		}

		if ( ( entities[output].Seen != 1 ) || ( entities[output].CaptureRole != PLAYBACK_OUTPUT ) )
		{
			return ( 0 );
		}

		path = ChannelControlPath( entities, entities[output].Source, terminal, channels, mask, kind, &feature );

		if ( path < 0 )
		{
			if ( MayReachEntity( entities, entities[output].Source, terminal ) )
			{
				return ( 0 );
			}

			continue;
		}

		if ( ( path ) && ( ( ! feature ) || ( ( selected ) && ( selected != feature ) ) ) )
		{
			return ( 0 );
		}

		if ( path )
		{
			selected = feature;
		}
	}

	return ( selected );
}

// --

SEC_CODE static S32
ChannelWritePath( const struct AudioGainEntity *entities, const struct AudioUnit *unit, U8 feature )
{
	U32 output;
	S32 capture;

	capture = ( unit->EndPoint & EPADR_Dir_Mask ) != 0;

	for ( output = 1; output < 256; output++ )
	{
		if ( ( entities[output].Output ) && ( output != unit->TerminalLink ) &&
			( ( capture ) || ( entities[output].StreamingOutput ) ) )
		{
			if ( ( unit->Protocol == AUDIO_PROTOCOL_UAC3 ) || ( entities[output].Seen != 1 ) || ( MayReachEntity( entities, entities[output].Source, feature ) ) )
			{
				return ( FALSE );
			}
		}
	}

	return ( TRUE );
}

// --

SEC_CODE static S32
OtherChannelStream( const U8 *data, U32 remaining, const struct AudioUnit *unit )
{
	U32 length;
	S32 other_stream;

	other_stream = FALSE;

	while ( remaining >= 2 )
	{
		length = data[0];

		if ( ( length < 2 ) || ( length > remaining ) )
		{
			return ( TRUE );
		}

		if ( data[1] == DSCTYPE_Interface_Association )
		{
			break;
		}

		if ( data[1] == DSCTYPE_Interface )
		{
			if ( length < sizeof( struct USB2_Interface_Desc ) )
			{
				return ( TRUE );
			}

			if ( ( data[5] == USBCLASS_Audio ) && ( data[6] == 1 ) )
			{
				break;
			}

			other_stream = ( data[2] != unit->InterfaceNr ) && ( data[5] == USBCLASS_Audio ) &&
				( data[6] == 2 ) && ( data[7] == unit->Protocol );
		}
		else if ( ( other_stream ) && ( length >= 4 ) && ( data[1] == 0x24 ) &&
			( data[2] == 1 ) && ( data[3] == unit->TerminalLink ) )
		{
			return ( TRUE );
		}

		data += length;
		remaining -= length;
	}

	return ( remaining == 1 );
}

// --

SEC_CODE void
Audio_FindGain( struct AudioUnit *unit, U32 configSize )
{
	struct AudioGainEntity entities[256];

	const U8 *data;
	U32 length;
	U32 remaining;
	U32 index;
	U32 entity;
	U32 output;
	U32 gain;
	U32 mute;
	U32 mute_candidate;
	U32 channel;
	U8 interface;
	U8 controlSize;
	U8 feature;
	U32 mask;
	S32 shared;
	S32 control;
	S32 associated;
	S32 uac2;
	S32 uac3;
	U32 feature_tail;
	S32 outputs_valid;
	S32 mute_valid;
	S32 mute_path;

	data = (PTR) unit->StartMsg->ConfigDescriptors;
	remaining = configSize;
	interface = 0;
	control = FALSE;
	associated = FALSE;
	uac3 = unit->Protocol == AUDIO_PROTOCOL_UAC3;
	uac2 = ( unit->Protocol == AUDIO_PROTOCOL_UAC2 ) || ( uac3 );
	feature_tail = uac3 ? 7 : 6;
	outputs_valid = TRUE;

	for ( index = 0; index < 256; index++ )
	{
		entities[index].Descriptor = NULL;
		entities[index].ChannelMuteMask = 0;
		entities[index].ChannelGainMask = 0;
		entities[index].ChannelWritable = 0;
		entities[index].AutomaticGainMask = 0;
		entities[index].AutomaticGainWritable = 0;
		entities[index].InputGainMask = 0;
		entities[index].InputGainWritable = 0;
		entities[index].Source = 0;
		entities[index].VolumeChannel = 0;
		entities[index].VolumeWritable = FALSE;
		entities[index].MasterMute = 0;
		entities[index].Input = FALSE;
		entities[index].Output = FALSE;
		entities[index].StreamingOutput = FALSE;
		entities[index].CaptureRole = CAPTURE_NONE;
		entities[index].CaptureChannels = 0;
		entities[index].Seen = 0;
	}

	while ( remaining >= 2 )
	{
		length = data[0];

		if ( ( length < 2 ) || ( length > remaining ) )
		{
			return;
		}

		if ( ( associated ) && ( uac2 ) && ( data[1] == 0x24 ) &&
			( ( length < 3 ) || ( ( data[2] == 3 ) && ( length < 12 ) ) ) )
		{
			outputs_valid = FALSE;
		}

		if ( ( data[1] == DSCTYPE_Interface ) && ( length >= sizeof( struct USB2_Interface_Desc ) ) )
		{
			if ( associated )
			{
				break;
			}

			control = ( data[3] == 0 ) && ( data[5] == USBCLASS_Audio ) && ( data[6] == 1 ) &&
				( data[7] == unit->Protocol ) && ( ( ! uac2 ) || ( data[2] == unit->Clock.Interface ) );
			interface = data[2];
			associated = ( control && uac2 );
		}
		else if ( ( control ) && ( length >= 4 ) && ( data[1] == 0x24 ) )
		{
			entity = data[3];

			if ( ( ! uac2 ) && ( data[2] == 1 ) && ( length >= 8 ) && ( data[7] <= length - 8 ) )
			{
				for ( index = 0; index < data[7]; index++ )
				{
					if ( data[8 + index] == unit->InterfaceNr )
					{
						associated = TRUE;
						break;
					}
				}
			}
			else if ( ( associated ) && ( data[2] >= 2 ) )
			{
				entities[entity].Seen = entities[entity].Seen ? 2 : 1;
				entities[entity].Descriptor = data;

				if ( ( data[2] == 2 ) && ( length >= ( uac3 ? 20U : uac2 ? 17U : 12U ) ) )
				{
					entities[entity].Input = TRUE;

					if ( data[5] > 1 )
					{
						entities[entity].CaptureRole = CAPTURE_INPUT;
						entities[entity].CaptureChannels = uac3 ?
							Audio_UAC3Channels( unit, configSize, data[12] | ( (U16) data[13] << 8 ) ) :
							data[uac2 ? 8 : 7];
					}
					else if ( ( data[4] == 1 ) && ( data[5] == 1 ) )
					{
						entities[entity].CaptureRole = PLAYBACK_INPUT;
						entities[entity].CaptureChannels = uac3 ?
							Audio_UAC3Channels( unit, configSize, data[12] | ( (U16) data[13] << 8 ) ) :
							data[uac2 ? 8 : 7];
					}
				}
				else if ( ( data[2] == 3 ) && ( length >= 9 ) )
				{
					entities[entity].Source = data[7];
					entities[entity].Output = TRUE;
					entities[entity].StreamingOutput = ( data[4] == 1 ) && ( data[5] == 1 );

					if ( ( entities[entity].StreamingOutput ) && ( length >= ( uac3 ? 19U : uac2 ? 12U : 9U ) ) )
					{
						entities[entity].CaptureRole = CAPTURE_OUTPUT;
					}
					else if ( length >= ( uac3 ? 19U : uac2 ? 12U : 9U ) )
					{
						entities[entity].CaptureRole = PLAYBACK_OUTPUT;
					}
				}
				else if ( ( data[2] == ( uac3 ? 6 : 5 ) ) && ( length >= 7 ) && ( data[4] == 1 ) )
				{
					entities[entity].Source = data[5];

					if ( length == ( uac3 ? 12U : uac2 ? 8U : 7U ) )
					{
						entities[entity].CaptureRole = CAPTURE_LINK;
					}
				}
				else if ( ( data[2] == ( uac3 ? 7 : 6 ) ) && ( length >= 8 ) )
				{
					entities[entity].Source = data[4];
					controlSize = data[5];

					if ( uac2 )
					{
						if ( ( length >= feature_tail + 4 ) && ( ! ( ( length - feature_tail ) % 4 ) ) )
						{
							entities[entity].CaptureRole = CAPTURE_FEATURE;
							entities[entity].CaptureChannels = ( length - feature_tail ) / 4 - 1;

							if ( data[5] & 1 )
							{
								entities[entity].MasterMute = data[5] & 3;
							}

							for ( channel = 0; ( channel <= entities[entity].CaptureChannels ) && ( channel <= AUDIO_UAC2_PCM_CHANNELS ); channel++ )
							{
								// Feature Unit bmaControls bits 13:12.
								if ( data[6 + 4 * channel] & 0x10 )
								{
									entities[entity].AutomaticGainMask |= 1U << channel;
								}

								if ( ( data[6 + 4 * channel] & 0x30 ) == 0x30 )
								{
									entities[entity].AutomaticGainWritable |= 1U << channel;
								}

								// Feature Unit bmaControls bits 21:20.
								if ( data[7 + 4 * channel] & 0x10 )
								{
									entities[entity].InputGainMask |= 1U << channel;
								}

								if ( ( data[7 + 4 * channel] & 0x30 ) == 0x30 )
								{
									entities[entity].InputGainWritable |= 1U << channel;
								}
							}

							for ( channel = 1; ( channel <= entities[entity].CaptureChannels ) && ( channel <= AUDIO_UAC2_PCM_CHANNELS ); channel++ )
							{
								if ( data[5 + 4 * channel] & 1 )
								{
									entities[entity].ChannelMuteMask |= 1U << ( channel - 1 );
								}

								if ( data[5 + 4 * channel] & 4 )
								{
									entities[entity].ChannelGainMask |= 1U << ( channel - 1 );
								}

								if ( ( data[5 + 4 * channel] & 3 ) == 3 )
								{
									entities[entity].ChannelWritable |= 1U << ( channel - 1 );
								}

								if ( ( data[5 + 4 * channel] & 12 ) == 12 )
								{
									entities[entity].ChannelWritable |= 1ULL << ( channel - 1 + AUDIO_UAC2_PCM_CHANNELS );
								}
							}
						}

						if ( ( entities[entity].CaptureRole == CAPTURE_FEATURE ) && ( data[5] & 4 ) )
						{
							entities[entity].VolumeChannel = 1;
							entities[entity].VolumeWritable = ( data[5] & 12 ) == 12;
						}
						else if ( ( entities[entity].CaptureRole == CAPTURE_FEATURE ) &&
							( unit->Format.Channels == 1 ) && ( length >= feature_tail + 8 ) && ( data[9] & 4 ) )
						{
							entities[entity].VolumeChannel = 2;
							entities[entity].VolumeWritable = ( data[9] & 12 ) == 12;
						}
					}
					else if ( ( controlSize ) && ( length >= 7U + controlSize ) && ( data[6] & 2 ) )
					{
						entities[entity].VolumeChannel = 1;
						entities[entity].VolumeWritable = TRUE;
					}
					else if ( ( unit->Format.Channels == 1 ) && ( controlSize ) &&
						( length >= 7U + 2U * controlSize ) && ( data[6 + controlSize] & 2 ) )
					{
						entities[entity].VolumeChannel = 2;
						entities[entity].VolumeWritable = TRUE;
					}

					if ( ( ! uac2 ) && ( controlSize ) && ( length >= 7U + controlSize ) &&
						( ! ( ( length - 7 ) % controlSize ) ) )
					{
						entities[entity].CaptureRole = CAPTURE_FEATURE;
						entities[entity].CaptureChannels = ( length - 7 ) / controlSize - 1;

						if ( data[6] & 1 )
						{
							entities[entity].MasterMute = 3;
						}
					}
				}
			}
		}

		data += length;
		remaining -= length;
	}

	entity = unit->TerminalLink;

	if ( ( ! associated ) || ( ! entity ) )
	{
		return;
	}

	if ( ! uac2 )
	{
		index = entity;

		for( channel = 0; ( channel < 255 ) && ( index ) && ( entities[index].Seen == 1 ) &&
			( ( entities[index].CaptureRole == CAPTURE_OUTPUT ) || ( entities[index].CaptureRole == CAPTURE_LINK ) ||
			  ( entities[index].CaptureRole == CAPTURE_FEATURE ) ); channel++ )
		{
			if ( ( entities[index].CaptureRole == CAPTURE_FEATURE ) &&
				( entities[index].CaptureChannels != unit->Layout.Channels ) )
			{
				break;
			}

			index = entities[index].Source;
		}

		if ( ( index ) && ( entities[index].Seen == 1 ) &&
			( ( entities[index].CaptureRole == CAPTURE_INPUT ) || ( entities[index].CaptureRole == PLAYBACK_INPUT ) ) &&
			( entities[index].CaptureChannels == unit->Layout.Channels ) )
		{
			data = entities[index].Descriptor;
			unit->Layout.PositionMask = (U32) data[8] | ( (U32) data[9] << 8 );
			unit->Layout.NamesStringIndex = data[10];
		}
	}

	gain = ChannelControlEntity( entities, unit, 1, FEATURE_STREAM_GAIN );

	mute = 0;
	mute_valid = TRUE;

	if ( unit->EndPoint & EPADR_Dir_Mask )
	{
		if ( ! entities[entity].StreamingOutput )
		{
			return;
		}

		mute = CaptureMute( entities, entity, unit->Format.Channels );
	}
	else
	{
		// Follow physical output paths back to the streaming input terminal.
		for( output = 1; output < 256; output++ )
		{
			if ( ( ! entities[output].Output ) || ( entities[output].StreamingOutput ) )
			{
				continue;
			}

			mute_candidate = 0;
			mute_path = TRUE;
			entity = output;

			for( index = 0; ( index < 255 ) && ( entity ) && ( entity != unit->TerminalLink ); index++ )
			{
				if ( entities[entity].MasterMute )
				{
					mute_path &= ! mute_candidate;
					mute_candidate = entity;
				}

				if ( ( ! entities[entity].Source ) && ( ! entities[entity].Input ) )
				{
					mute_valid = FALSE;
				}

				entity = entities[entity].Source;
			}

			if ( entity == unit->TerminalLink )
			{
				mute_valid &= ( mute_path ) && ( mute_candidate ) && ( ( ! mute ) || ( mute == mute_candidate ) );
				mute = mute_candidate;
			}
			else if ( entity )
			{
				mute_valid = FALSE;
			}
		}
	}

	if ( uac2 )
	{
		unit->ChannelControlInterface = interface;
		unit->ChannelMuteWritable = 0;
		unit->ChannelGainWritable = 0;

		shared = OtherChannelStream( data, remaining, unit );

		for ( channel = 0; channel < MIN( unit->Format.Channels, AUDIO_UAC2_PCM_CHANNELS ); channel++ )
		{
			mask = 1U << channel;

			feature = ChannelControlEntity( entities, unit, mask, FEATURE_MUTE );

			unit->ChannelMuteEntity[channel] = feature;

			if ( ( ! shared ) && ( entities[feature].ChannelWritable & mask ) &&
				( ChannelWritePath( entities, unit, feature ) ) )
			{
				unit->ChannelMuteWritable |= mask;
			}

			feature = ChannelControlEntity( entities, unit, mask, FEATURE_VOLUME );

			unit->ChannelGainEntity[channel] = feature;

			if ( ( ! shared ) && ( entities[feature].ChannelWritable & ( (U64) mask << AUDIO_UAC2_PCM_CHANNELS ) ) &&
				( ChannelWritePath( entities, unit, feature ) ) )
			{
				unit->ChannelGainWritable |= mask;
			}
		}

		if ( unit->EndPoint & EPADR_Dir_Mask )
		{
			for ( channel = 0; channel <= MIN( unit->Format.Channels, AUDIO_UAC2_PCM_CHANNELS ); channel++ )
			{
				mask = 1U << channel;

				feature = ChannelControlEntity( entities, unit, mask, FEATURE_AUTOMATIC_GAIN );

				unit->AutomaticGainEntity[channel] = feature;

				if ( ( outputs_valid ) && ( ! shared ) && ( entities[feature].AutomaticGainWritable & mask ) &&
					( ChannelWritePath( entities, unit, feature ) ) )
				{
					unit->AutomaticGainWritable |= mask;
				}

				feature = ChannelControlEntity( entities, unit, mask, FEATURE_INPUT_GAIN );

				unit->InputGainEntity[channel] = feature;

				if ( ( outputs_valid ) && ( ! shared ) && ( entities[feature].InputGainWritable & mask ) &&
					( ChannelWritePath( entities, unit, feature ) ) )
				{
					unit->InputGainWritable |= mask;
				}
			}
		}
	}

	if ( gain )
	{
		unit->GainInterface = interface;
		unit->GainEntity = gain;
		unit->GainChannel = entities[gain].VolumeChannel - 1;
		unit->GainWritable = ( entities[gain].VolumeWritable ) &&
			( ( ! uac3 ) || ( ChannelWritePath( entities, unit, gain ) ) );
	}

	if ( ( mute ) && ( mute_valid ) )
	{
		unit->MuteInterface = interface;
		unit->MuteEntity = mute;
		unit->MuteWritable = ( entities[mute].MasterMute == 3 ) &&
			( ( ! uac3 ) || ( ChannelWritePath( entities, unit, mute ) ) );
	}
}

// --
