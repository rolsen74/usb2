#ifndef USB2_SDR_PLAYBACK_H
#define USB2_SDR_PLAYBACK_H

#include "../../Audio/Common/AudioDevice.h"
#include "FM.h"

#define SDR_PLAYBACK_BLOCKS 2U
#define SDR_PLAYBACK_SLOTS ( AUDIO_MAX_QUEUED_WRITES + 1 )
#define SDR_PLAYBACK_UNITY 65536U

struct SDRPlaybackSlot
{
	struct IOStdReq *Request;
	U8 *Buffer;
	S32 Aborted;
};

struct SDRPlayback
{
	struct MsgPort *Port;
	struct SDRPlaybackSlot Slots[SDR_PLAYBACK_SLOTS];
	struct AudioFormat Format;
	U8 *Staging;
	U32 BufferBytes;
	U32 QuantumBytes;
	U32 StagedBytes;
	U32 StagedBlocks;
	U32 BlockFrames;
	U32 SampleBytes;
	U32 Gain;
	U32 Depth;
	U32 Head;
	U32 Pending;
	U64 GapUS;
	U32 Unit;
	U32 SkippedBlocks;
	U32 ShortBytes;
	U32 DroppedSinceReply;
	S32 Opened;
};

S32 SDR_OpenPlayback( struct SDRPlayback *play, U32 output, U32 sampleRate );
S32 SDR_ClosePlayback( struct SDRPlayback *play );
S32 SDR_AccountPlayback( struct SDRPlayback *play, const struct IOStdReq *request, S32 error );
S32 SDR_ServicePlayback( struct SDRPlayback *play );
S32 SDR_QueuePlayback( struct SDRPlayback *play, const U8 *pcm, U32 frames );

#endif
