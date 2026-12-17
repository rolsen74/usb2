#ifndef INTERFACES_BLUETOOTH2AUDIO_H
#define INTERFACES_BLUETOOTH2AUDIO_H

#include <exec/interfaces.h>
#include <libraries/bluetooth2.h>

#define BLUETOOTH2_AUDIO_INTERFACE "audio-route"
#define BLUETOOTH2_AUDIO_VERSION 1

struct BTControllerLocation;

struct BTAudioRoute
{
	struct BTAudioPCM PCM;
	// Called on the controller task after successfully submitting a media packet.
	void (*Sent)( void *context, uint32_t frames );
};

struct Bluetooth2AudioIFace
{
	struct InterfaceData Data;
	ULONG APICALL (*Obtain)( struct Bluetooth2AudioIFace *Self );
	ULONG APICALL (*Release)( struct Bluetooth2AudioIFace *Self );
	void APICALL (*Expunge)( struct Bluetooth2AudioIFace *Self );
	struct Interface *APICALL (*Clone)( struct Bluetooth2AudioIFace *Self );
	int32_t APICALL (*AddController)( struct Bluetooth2AudioIFace *Self, struct MsgPort *port,
		const struct BTControllerLocation *location );
	enum BTHCIResult APICALL (*PlayController)( struct Bluetooth2AudioIFace *Self, const uint8_t *local,
		struct BTAudioRoute *route, struct BTHCIError *error );
	enum BTHCIResult APICALL (*Play)( struct Bluetooth2AudioIFace *Self, const struct BTACLTransport *transport,
		struct BTAudioRoute *route, struct BTHCIError *error );
};

#endif
