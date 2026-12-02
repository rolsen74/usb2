
#ifndef USB2_MIDI_H
#define USB2_MIDI_H

#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/usb2.h>

#define MIDI_SUBCLASS 3
#define MIDI_PACKET 4U
#define MIDI_BUFFER 1024U

#define MIDI_ENDPOINT_NAME_MAX 98U

enum MIDIDiscovery
{
	MIDI_DISCOVER_NONE,
	MIDI_DISCOVER_INFO,
	MIDI_DISCOVER_IDENTITY,
	MIDI_DISCOVER_NAME,
	MIDI_DISCOVER_PRODUCT_ID,
	MIDI_DISCOVER_STREAM_CONFIG,
	MIDI_DISCOVER_FUNCTION_BLOCK,
	MIDI_DISCOVER_FUNCTION_BLOCK_NAME
};

enum MIDINameResult
{
	MIDI_NAME_MORE,
	MIDI_NAME_COMPLETE,
	MIDI_NAME_INVALID
};

struct MIDIEndpointName
{
	U8 Bytes[MIDI_ENDPOINT_NAME_MAX];
	U32 Length;
};

struct MIDIGroupEndpoint
{
	const U8 *IDs;
	U8 Count;
	U8 Address;
	U8 Type;
};

BOOL MIDI_EndpointGroups( const U8 *setting, const U8 *end, struct MIDIGroupEndpoint *endpoints );
U8 *MIDI_LoadConfig( struct USB2_Interface *ifc, U32 *size );
const U8 *MIDI_FindSetting( const U8 *config, U32 size, U32 number, U8 version );
const U8 *MIDI_FindSettingAlt( const U8 *config, U32 size, U32 number, U8 version, S32 alternate );
BOOL MIDI_Find( U32 index, struct USB2_Interface *ifc, U8 version, U8 *alt );
BOOL MIDI_ReadInterface( struct USB2_EPResource *resource, U32 number, U8 request, U16 value, U8 *data, U16 length );
U8 MIDI_CheckEndpoint( struct USB2_Interface *ifc, struct USB2_Register *reg, U8 alt, U8 address );
BOOL MIDI_CheckEndpointPair( struct USB2_Interface *ifc, struct USB2_Register *reg, U8 alt,
	U8 out, U8 in, U8 *outType, U8 *inType );
struct USB2_Interface *MIDI_LiveInterface( const struct USB2_Interface *ifc );
BOOL MIDI_Detached( struct USB2_Register *reg );
S32 MIDI_EndpointDiscover( struct USB2_Interface *ifc, U8 alt, U8 out, U8 in, enum MIDIDiscovery kind, U8 block );
enum MIDINameResult MIDI_AppendEndpointText( struct MIDIEndpointName *name, const U8 *packet, enum MIDIDiscovery kind );
void MIDI_ShowEndpointText( const struct MIDIEndpointName *name, const char *label );
S32 MIDI_Run( struct USB2_Interface *ifc, const U8 *data, U32 size, U8 version, U8 alt, U8 address );
S32 MIDI_Groups( struct USB2_Interface *ifc, U8 alt );
S32 MIDI_Transfer( struct USB2_Register *reg, struct USB2_EPResource *ep, const U8 *data, U32 size, U8 version );
U32 MIDI_Parse( const char *text, U8 *buffer, U32 capacity, U8 version );
U32 MIDI_UMPSize( U8 first );
void MIDI_SwapWords( U8 *buffer, U32 size );

#endif
