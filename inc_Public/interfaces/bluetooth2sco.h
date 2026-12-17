#ifndef INTERFACES_BLUETOOTH2SCO_H
#define INTERFACES_BLUETOOTH2SCO_H

#include <exec/interfaces.h>
#include <libraries/bluetooth2.h>

#define BLUETOOTH2_SCO_INTERFACE "sco"
#define BLUETOOTH2_SCO_VERSION 1
#define BT_SCO_MAX_INTERVALS 16
#define BT_SCO_LOST_INTERVAL 0xffffU

struct BTControllerLocation;
struct BTSCOWire;
struct MsgPort;

struct BTSCOBatch
{
	// Buffers hold Count consecutive slots of the transport's IN/OUT stride.
	// A direction is unused when its buffer is NULL. Lengths are per slot.
	const uint8_t *Out;
	const uint16_t *OutLengths;
	uint8_t *In;
	uint16_t *InLengths;
	uint32_t Count;
};

struct BTSCOLink
{
	// Link-layer eSCO payload lengths. Both are zero for SCO.
	uint16_t Handle;
	uint16_t RxPacketLength;
	uint16_t TxPacketLength;
	uint8_t LinkType;
	uint8_t AirMode;
	// HCI transmit limits reported by Read Buffer Size.
	uint8_t TxPayloadMax;
	uint16_t TxBuffers;
};

struct BTSCOSession
{
	void *Context;
	uint8_t Address[6];
	uint16_t MinimumBytesPerInterval;
	uint32_t TxBandwidth;
	uint32_t RxBandwidth;
	uint16_t MaxLatency;
	uint16_t VoiceSetting;
	uint16_t PacketTypes;
	uint8_t RetransmissionEffort;
	uint32_t Cancel;
	// Runs on the controller worker. Borrowed objects are valid during this call.
	enum BTHCIResult (*Exchange)( void *context, const struct BTSCOLink *link,
		const struct BTSCOWire *wire, struct BTHCIError *error );
};

struct BTSCOStream
{
	void *Context;
	uint32_t Intervals;
	// Each batch is a multiple of BatchAlignment slots (0 means 1).
	// Keep every transmitted HCI packet within a single batch.
	uint8_t BatchAlignment;
	// Buffers are borrowed. Lengths describe individual one-ms slots.
	int32_t (*Produce)( void *context, uint8_t *slots, uint16_t *lengths, uint32_t count, uint16_t stride );
	int32_t (*Consume)( void *context, const uint8_t *slots, const uint16_t *lengths, uint32_t count, uint16_t stride );
};

struct BTSCOWire
{
	struct BTHCITransport HCI;
	uint16_t InStride;
	uint16_t OutStride;
	// Transfers up to BT_SCO_MAX_INTERVALS one-ms USB slots in either direction.
	// Returns a USB error or zero. InLengths may report BT_SCO_LOST_INTERVAL.
	int32_t (*Transfer)( void *context, const struct BTSCOBatch *batch );
	// Optional controller-scheduled streaming. A NULL callback disables its direction.
	int32_t (*Stream)( void *context, const struct BTSCOStream *stream );
	// Nonblocking while streaming. Zero length means no complete HCI event.
	int32_t (*PollEvent)( void *context, const uint8_t **data, uint32_t *length );
};

struct Bluetooth2SCOIFace
{
	struct InterfaceData Data;
	ULONG APICALL (*Obtain)( struct Bluetooth2SCOIFace *Self );
	ULONG APICALL (*Release)( struct Bluetooth2SCOIFace *Self );
	void APICALL (*Expunge)( struct Bluetooth2SCOIFace *Self );
	struct Interface *APICALL (*Clone)( struct Bluetooth2SCOIFace *Self );
	int32_t APICALL (*AddController)( struct Bluetooth2SCOIFace *Self, struct MsgPort *port,
		const struct BTControllerLocation *location );
	enum BTHCIResult APICALL (*Connect)( struct Bluetooth2SCOIFace *Self, uint32_t unit,
		struct BTSCOSession *session, struct BTHCIError *error );
	enum BTHCIResult APICALL (*Run)( struct Bluetooth2SCOIFace *Self, const struct BTSCOWire *wire,
		struct BTSCOSession *session, struct BTHCIError *error );
};

#endif
