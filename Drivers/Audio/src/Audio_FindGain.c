
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"

// --

struct AudioGainEntity
{
	U8 Source;
	U8 VolumeChannel;
	U8 Output;
	U8 StreamingOutput;
};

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
	U32 candidate;
	U32 gain;
	U8 interface;
	U8 controlSize;
	S32 control;
	S32 associated;
	S32 uac2;

	data = (PTR) unit->StartMsg->ConfigDescriptors;
	remaining = configSize;
	interface = 0;
	control = FALSE;
	associated = FALSE;
	uac2 = ( unit->Protocol == AUDIO_PROTOCOL_UAC2 );

	for ( index = 0; index < 256; index++ )
	{
		entities[index].Source = 0;
		entities[index].VolumeChannel = 0;
		entities[index].Output = FALSE;
		entities[index].StreamingOutput = FALSE;
	}

	while ( remaining >= 2 )
	{
		length = data[0];

		if ( ( length < 2 ) || ( length > remaining ) )
		{
			return;
		}

		if ( ( data[1] == DSCTYPE_Interface ) && ( length >= sizeof( struct USB2_Interface_Desc ) ) )
		{
			if ( associated )
			{
				break;
			}

			control = ( data[3] == 0 ) && ( data[5] == USBCLASS_Audio ) && ( data[6] == 1 ) &&
				( data[7] == unit->Protocol ) && ( ( ! uac2 ) || ( data[2] == unit->ClockInterface ) );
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
			else if ( associated )
			{
				if ( ( data[2] == 3 ) && ( length >= 9 ) )
				{
					entities[entity].Source = data[7];
					entities[entity].Output = TRUE;
					entities[entity].StreamingOutput = ( data[4] == 1 ) && ( data[5] == 1 );
				}
				else if ( ( data[2] == 5 ) && ( length >= 7 ) && ( data[4] == 1 ) )
				{
					entities[entity].Source = data[5];
				}
				else if ( ( data[2] == 6 ) && ( length >= 8 ) )
				{
					entities[entity].Source = data[4];
					controlSize = data[5];

					if ( uac2 )
					{
						// Two bits per control. Require both read and write access.
						if ( ( length >= 10 ) && ( ( data[5] & 12 ) == 12 ) )
						{
							entities[entity].VolumeChannel = 1;
						}
						else if ( ( unit->Format.Channels == 1 ) && ( length >= 14 ) && ( ( data[9] & 12 ) == 12 ) )
						{
							entities[entity].VolumeChannel = 2;
						}
					}
					else if ( ( controlSize ) && ( length >= 7U + controlSize ) && ( data[6] & 2 ) )
					{
						entities[entity].VolumeChannel = 1;
					}
					else if ( ( unit->Format.Channels == 1 ) && ( controlSize ) &&
						( length >= 7U + 2U * controlSize ) && ( data[6 + controlSize] & 2 ) )
					{
						entities[entity].VolumeChannel = 2;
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

	gain = 0;

	if ( unit->EndPoint & EPADR_Dir_Mask )
	{
		if ( ! entities[entity].StreamingOutput )
		{
			return;
		}

		for( index = 0; ( index < 255 ) && ( entity ); index++ )
		{
			if ( entities[entity].VolumeChannel )
			{
				gain = entity;
				break;
			}

			entity = entities[entity].Source;
		}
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

			candidate = 0;
			entity = output;

			for( index = 0; ( index < 255 ) && ( entity ) && ( entity != unit->TerminalLink ); index++ )
			{
				if ( entities[entity].VolumeChannel )
				{
					candidate = entity;
				}

				entity = entities[entity].Source;
			}

			if ( entity == unit->TerminalLink )
			{
				if ( ( ! candidate ) || ( ( gain ) && ( gain != candidate ) ) )
				{
					return;
				}

				gain = candidate;
			}
		}
	}

	if ( gain )
	{
		unit->GainInterface = interface;
		unit->GainEntity = gain;
		unit->GainChannel = entities[gain].VolumeChannel - 1;
	}
}

// --
