#ifndef USB2_CAMD_BRIDGE_H
#define USB2_CAMD_BRIDGE_H

#include "MIDI.h"

#include <interfaces/camd.h>

extern struct CamdIFace *ICamd;

#define CAMD_CABLES 16
#define CAMD_SYSEX_MAX 16384U

struct CamdCable
{
	struct MidiLink *Link;
	U8 *SysEx;
	U32 SysExUsed;
	U8 Message[3];
	U8 Used;
};

struct CamdPipe
{
	struct CamdPipe *Next;
	struct USB2_EPResource *EP;
	struct MidiNode *Node;
	struct CamdCable Cables[CAMD_CABLES];
	U8 *SysEx;
	U32 SysExSize;
	U32 SysExOffset;
	U8 SysExCable;
	U8 Address;
	U8 CableCount;
	BOOL Pending;
};

struct CamdSession
{
	struct CamdSession *Next;
	struct USB2_Register *Reg;
	struct CamdPipe *Pipes;
	USB2_ID ID;
	char Name[56];
};

struct CamdSession *Camd_Open( struct USB2_Interface *ifc, struct MsgPort *ioport, S32 signal );
void Camd_Close( struct CamdSession *session );
void Camd_ClosePipe( struct CamdPipe *pipe );
BOOL Camd_Pump( struct CamdSession *session );

U8 Camd_MessageLength( U8 status );
U8 Camd_PacketLength( U8 cin );
BOOL Camd_EncodeMessage( U8 *packet, U8 cable, const U8 *message );
U32 Camd_EncodeSysEx( U8 *packet, U8 cable, const U8 *data, U32 size );
void Camd_Receive( struct CamdCable *cable, const U8 *data, U32 size );

#endif
