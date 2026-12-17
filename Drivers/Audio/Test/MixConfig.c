
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include <devices/usb2env.h>
#include <string.h>
#include <stddef.h>
#include "MixTest.h"

// --

#define MIX_CONFIG_VERSION 8U
#define MIX_CONFIG_ADDED_IDS ( ( MIX_OUTPUTS - MIX_LEGACY_OUTPUTS ) * AUDIO_ENDPOINT_ID_SIZE )
#define MIX_CONFIG_OLD_OFFSET( field ) ( offsetof( struct MixConfig, field ) - MIX_CONFIG_ADDED_IDS )
#define MIX_CONFIG_V1_SIZE MIX_CONFIG_OLD_OFFSET( LegacyAppIDs )
#define MIX_CONFIG_V2_SIZE MIX_CONFIG_OLD_OFFSET( PauseOnLoss )
#define MIX_CONFIG_V3_SIZE MIX_CONFIG_OLD_OFFSET( Discover )
#define MIX_CONFIG_V4_SIZE MIX_CONFIG_OLD_OFFSET( Apps )
#define MIX_CONFIG_V5_SIZE MIX_CONFIG_OLD_OFFSET( AutoOutputs )
#define MIX_CONFIG_V6_SIZE MIX_CONFIG_OLD_OFFSET( OutputLevel )
#define MIX_CONFIG_V7_SIZE offsetof( struct MixConfig, OutputLevel )
#define MIX_CONFIG_NAME USB2_ENV( "USB2-AudioMix" )
#define MIX_CONFIG_FLAGS ( GVF_GLOBAL_ONLY | GVF_BINARY_VAR | GVF_DONT_NULL_TERM )

// --

static BOOL
Mix_DuplicateID( const struct MixConfig *config, U32 slot )
{
	U32 index;

	for( index = 0; index < slot; index++ )
	{
		if ( ! strcmp( config->IDs[index], config->IDs[slot] ) )
		{
			return ( TRUE );
		}
	}

	return ( FALSE );
}

// --

static BOOL
Mix_ValidConfig( const struct MixConfig *config )
{
	U32 index;

	if ( ( config->Version != MIX_CONFIG_VERSION ) || ( config->Default > MIX_OUTPUTS ) ||
		( config->Master > 100 ) || ( config->Muted >> MIX_STREAMS ) ||
		( config->PauseOnLoss > 1 ) || ( config->Discover > 1 ) || ( config->AutoOutputs >> MIX_OUTPUTS ) ||
		( ( config->AutoOutputs ) && ( ! config->Discover ) ) )
	{
		return ( FALSE );
	}

	for( index = 0; index < MIX_OUTPUTS; index++ )
	{
		if ( ( ! memchr( config->IDs[index], 0, sizeof( config->IDs[index] ) ) ) ||
			( ( config->OutputLevel[index] & ~USB2_AHI_PLAYBACK_MUTED ) > 100 ) ||
			( ( config->AutoOutputs & ( 1U << index ) ) && ( ! config->IDs[index][0] ) ) ||
			( ( config->IDs[index][0] ) && ( Mix_DuplicateID( config, index ) ) ) )
		{
			return ( FALSE );
		}
	}

	if ( ( ( ! config->Discover ) && ( ! config->IDs[0][0] ) ) ||
		( ( config->Default ) && ( ! config->IDs[config->Default - 1][0] ) ) )
	{
		return ( FALSE );
	}

	for( index = 0; index < MIX_STREAMS; index++ )
	{
		if ( ( ! memchr( config->LegacyAppIDs[index], 0, sizeof( config->LegacyAppIDs[index] ) ) ) ||
			( config->Gain[index] > 100 ) || ( config->Selected[index] > MIX_OUTPUTS ) ||
			( ( config->Selected[index] ) && ( ! config->IDs[config->Selected[index] - 1][0] ) ) )
		{
			return ( FALSE );
		}
	}

	for( index = 0; index < MIX_APP_COUNT; index++ )
	{
		if ( ( ! memchr( config->Apps[index].ID, 0, sizeof( config->Apps[index].ID ) ) ) ||
			( config->Apps[index].Gain > 100 ) || ( config->Apps[index].Muted > 1 ) )
		{
			return ( FALSE );
		}
	}

	return ( TRUE );
}

// --

BOOL
Mix_InitConfig( struct MixConfig *config, U32 count, char *const *ids )
{
	U32 index;

	if ( count > MIX_OUTPUTS )
	{
		return ( FALSE );
	}

	memset( config, 0, sizeof( *config ) );

	for( index = 0; index < count; index++ )
	{
		if ( ( ! ids[index][0] ) || ( strlen( ids[index] ) >= AUDIO_ENDPOINT_ID_SIZE ) )
		{
			Printf( "Specify distinct output IDs from USB2Audio LIST.\n" );

			return ( FALSE );
		}

		strcpy( config->IDs[index], ids[index] );

		if ( Mix_DuplicateID( config, index ) )
		{
			Printf( "Specify distinct output IDs from USB2Audio LIST.\n" );

			return ( FALSE );
		}
	}

	config->Version = MIX_CONFIG_VERSION;
	config->Default = count ? MIX_FIRST : MIX_FOLLOW;
	config->Master = 100;
	config->Discover = ! count;

	for( index = 0; index < MIX_STREAMS; index++ )
	{
		config->Gain[index] = 100;
	}

	return ( TRUE );
}

// --

static BOOL
Mix_MigrateConfig( struct MixConfig *config, const U8 *buffer, S32 length )
{
	U32 version;
	U32 idBytes;
	U32 stream;
	U32 app;

	switch( length )
	{
		case MIX_CONFIG_V1_SIZE: version = 1; break;
		case MIX_CONFIG_V2_SIZE: version = 2; break;
		case MIX_CONFIG_V3_SIZE: version = 3; break;
		case MIX_CONFIG_V4_SIZE: version = 4; break;
		case MIX_CONFIG_V5_SIZE: version = 5; break;
		case MIX_CONFIG_V6_SIZE: version = 6; break;
		case MIX_CONFIG_V7_SIZE: version = 7; break;
		case sizeof( *config ): version = MIX_CONFIG_VERSION; break;
		default: return ( FALSE );
	}

	memset( config, 0, sizeof( *config ) );

	if ( version < 7 )
	{
		idBytes = MIX_LEGACY_OUTPUTS * AUDIO_ENDPOINT_ID_SIZE;

		memcpy( config->IDs, buffer, idBytes );

		memcpy( & config->Version, buffer + idBytes, length - idBytes );
	}
	else
	{
		memcpy( config, buffer, length );
	}

	if ( config->Version != version )
	{
		return ( FALSE );
	}

	config->Version = MIX_CONFIG_VERSION;

	if ( ! Mix_ValidConfig( config ) )
	{
		return ( FALSE );
	}

	if ( version < 5 )
	{
		for( stream = 0; stream < MIX_STREAMS; stream++ )
		{
			if ( config->LegacyAppIDs[stream][0] )
			{
				for( app = 0; app < MIX_APP_COUNT; app++ )
				{
					if ( ! config->Apps[app].ID[0] )
					{
						strcpy( config->Apps[app].ID, config->LegacyAppIDs[stream] );

						config->Apps[app].Gain = config->Gain[stream];
						config->Apps[app].Muted = !! ( config->Muted & ( 1U << stream ) );
						break;
					}

					if ( ! strcmp( config->Apps[app].ID, config->LegacyAppIDs[stream] ) )
					{
						break;
					}
				}
			}
		}
	}

	return ( TRUE );
}

// --

BOOL
Mix_LoadConfig( struct MixConfig *config )
{
	U8 buffer[sizeof( *config ) + 1];
	S32 length;

	length = GetVar( MIX_CONFIG_NAME, (PTR) buffer, sizeof( buffer ), MIX_CONFIG_FLAGS );

	if ( ( length > 0 ) && ( length <= (S32) sizeof( *config ) ) &&
		( Mix_MigrateConfig( config, buffer, length ) ) )
	{
		return ( TRUE );
	}

	Printf( "No valid saved mixer settings. Discovering playback outputs.\n" );

	return ( FALSE );
}

// --

BOOL
Mix_SaveConfig( const struct MixStatus *status )
{
	struct MixConfig config;
	const struct MixOutputStatus *output;

	U32 index;

	memset( & config, 0, sizeof( config ) );

	config.Version = MIX_CONFIG_VERSION;
	config.Default = status->Default;
	config.Master = status->Master;
	config.PauseOnLoss = !! status->PauseOnLoss;
	config.Discover = !! status->Discover;
	config.AutoOutputs = status->AutoOutputs;

	for( index = 0; index < MIX_OUTPUTS; index++ )
	{
		output = Mix_StatusOutput( status, index );

		memcpy( config.IDs[index], output->ID, sizeof( config.IDs[index] ) );
		config.OutputLevel[index] = ( status->ControlsVersion == 1 ) ? status->OutputLevel[index] : 0;
	}

	for( index = 0; index < MIX_STREAMS; index++ )
	{
		config.Selected[index] = status->Slots[index].Selected;
		config.Gain[index] = status->Slots[index].Gain;
		config.Muted |= (U32) status->Slots[index].Muted << index;
	}

	memcpy( config.Apps, status->Apps, sizeof( config.Apps ) );

	if ( ( ! Mix_ValidConfig( & config ) ) ||
		( ! USB2_SetEnv( IDOS, MIX_CONFIG_NAME, (PTR) & config, sizeof( config ), MIX_CONFIG_FLAGS | GVF_SAVE_VAR ) ) )
	{
		Printf( "Could not save mixer settings.\n" );

		return ( FALSE );
	}

	Printf( "Saved mixer settings. Start USB2Audio MIX SERVER to reuse them.\n" );

	return ( TRUE );
}
