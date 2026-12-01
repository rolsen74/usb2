
#ifndef USB2_MIDI_H
#define USB2_MIDI_H

#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/usb2.h>

#define MIDI_SUBCLASS 3
#define MIDI_PACKET 4U
#define MIDI_BUFFER 1024U

struct MIDIGroupEndpoint
{
	const U8 *IDs;
	U8 Count;
	U8 Address;
};

BOOL MIDI_EndpointGroups( const U8 *setting, const U8 *end, struct MIDIGroupEndpoint *endpoints );
U8 *MIDI_LoadConfig( struct USB2_Interface *ifc, U32 *size );
const U8 *MIDI_FindSetting( const U8 *config, U32 size, U32 number, U8 version );
BOOL MIDI_Find( U32 index, struct USB2_Interface *ifc, U8 version, U8 *alt );
S32 MIDI_Run( struct USB2_Interface *ifc, const U8 *data, U32 size, U8 version, U8 alt );
S32 MIDI_Groups( struct USB2_Interface *ifc, U8 alt );
S32 MIDI_Transfer( struct USB2_Register *reg, struct USB2_EPResource *ep, const U8 *data, U32 size, U8 version );
U32 MIDI_Parse( const char *text, U8 *buffer, U32 capacity, U8 version );
U32 MIDI_UMPSize( U8 first );
void MIDI_SwapWords( U8 *buffer, U32 size );

#endif
