
#ifndef USB2_AUDIO_MIX_TEST_H
#define USB2_AUDIO_MIX_TEST_H

#include <proto/exec.h>
#include <proto/dos.h>
#include <devices/timer.h>
#include <devices/usb2.h>
#include <dos/dos.h>
#include <dos/dosextens.h>
#include <devices/usb2mixer.h>
#include "../Common/AudioDevice.h"

#define MIX_PORT "USB2Audio.MixTest.18"
#define MIX_STREAMS 8U
#define MIX_APP_COUNT 32U
#define MIX_TEST_STREAM MIX_STREAMS
#define MIX_ENGINE_STREAMS ( MIX_STREAMS + 1U )
#define MIX_OUTPUTS AUDIO_MIXER_MAX_OUTPUTS
#define MIX_LEGACY_OUTPUTS 2U
#define MIX_WRITES 3U
// The original message size stays fixed for control requests and older clients.
#define MIX_MESSAGE_FRAMES 2048U
#define MIX_EXTENDED_FRAMES USB2_MIXER_MAX_WRITE_FRAMES
#define MIX_QUEUE_FRAMES 16384U
#define MIX_QUEUE_MS 85U
#define MIX_BATCH_MS 20U
#define MIX_OUTPUT_FRAMES 2048U
#define MIX_TEST_FRAMES 4096U
#define MIX_CHANNELS 2U
#define MIX_FILTER_RADIUS 24U
#define MIX_FILTER_TAPS ( MIX_FILTER_RADIUS * 2U + 1U )
#define MIX_FILTER_PHASE_BITS 5U
#define MIX_FILTER_PHASES ( 1U << MIX_FILTER_PHASE_BITS )
#define MIX_LABEL_SIZE USB2_MIXER_NAME_SIZE
#define MIX_ANY_STREAM ~0U
#define MIX_GAIN_SCALE 256
#define MIX_GAIN_RAMP_HZ 200U
#define MIX_FRAME_BYTES 4U
#define MIX_OUTPUT_FRAME_MAX_BYTES ( MIX_CHANNELS * 4U )
#define MIX_PHASE_BITS 16U
#define MIX_PHASE_MASK ( ( 1U << MIX_PHASE_BITS ) - 1U )
#define MIX_FOLLOW 0U
#define MIX_FIRST 1U
#define MIX_MIN_RATE USB2_MIXER_SAMPLE_MIN_RATE
#define MIX_MAX_RATE USB2_MIXER_SAMPLE_MAX_RATE
#define MIX_TICK_US 100000U
#define MIX_OUTPUT_TIMEOUT 30U
#define MIX_OPEN_TIMEOUT 100U
#define MIX_MAX_EMPTY_WRITES 4U
#define MIX_CLIENT_TIMEOUT 100U
#define MIX_IDLE_TICKS 30U
#define MIX_RETRY_TICKS 20U
#define MIX_SCAN_TICKS 20U
#define MIX_SCAN_MAX_TICKS 300U
#define MIX_WAIT_MASK ( USB2_MIXER_WAIT_WRITABLE | USB2_MIXER_WAIT_ROUTE | USB2_MIXER_WAIT_DRAIN )

// --

enum MixOperation
{
	MIX_START,
	MIX_SAMPLES,
	MIX_DRAIN,
	MIX_STOP,
	MIX_GAIN,
	MIX_MUTE,
	MIX_MASTER,
	MIX_ROUTE,
	MIX_CLIENT_ROUTE,
	MIX_CLIENT_STATUS,
	MIX_CLIENT_PROGRESS,
	MIX_CLIENT_WAIT,
	MIX_DEFAULT,
	MIX_LOSS_POLICY,
	MIX_REOPEN,
	MIX_ATTACH,
	MIX_TEST_SOUND,
	MIX_STATUS,
	MIX_STOP_SERVER,
	MIX_FLUSH,
	MIX_STATUS_ALL,
	MIX_OUTPUT_GAIN,
	MIX_OUTPUT_MUTE,
	MIX_MASTER_MUTE,
	MIX_SAVE_MASTER
};

enum MixResult
{
	MIX_DEFERRED = -1,
	MIX_OK = USB2_MIXER_OK,
	MIX_RETRY = USB2_MIXER_RETRY,
	MIX_UNAVAILABLE = USB2_MIXER_UNAVAILABLE,
	MIX_BUSY = USB2_MIXER_BUSY,
	MIX_INVALID = USB2_MIXER_INVALID,
	MIX_DROPPED = USB2_MIXER_DROPPED,
	MIX_SHUTDOWN = USB2_MIXER_SHUTDOWN,
	MIX_STALE = USB2_MIXER_STALE,
	MIX_SUPERSEDED = USB2_MIXER_SUPERSEDED
};

enum MixOutputState
{
	MIX_CLOSED,
	MIX_IDLE,
	MIX_OPENING,
	MIX_STARTING,
	MIX_READY,
	MIX_RETIRING,
	MIX_CLOSING,
	MIX_OPEN_TIMED_OUT
};

enum MixStreamState
{
	MIX_STREAM_PLAYING,
	MIX_STREAM_DRAINING,
	MIX_STREAM_FLUSHING
};

struct MixOutputStatus
{
	char ID[AUDIO_ENDPOINT_ID_SIZE];
	char Name[AUDIO_ENDPOINT_NAME_SIZE];
	U32 State;
	U32 Transport;
	U32 Rate;
	U32 Bits;
	U32 MixedBatches;
	U32 ShortWrites;
	S32 Error;
};

struct MixOutputProgress
{
	U64 Submitted;
	U64 Completed;
	U64 GapUS;
	U32 Gaps;
};

struct MixStreamStatus
{
	char Name[MIX_LABEL_SIZE];
	char AppID[USB2_MIXER_APP_ID_SIZE];

	U32 Selected;
	U32 Active;
	U32 Token;
	U32 Gain;
	U32 Rate;
	U32 Frames;
	U32 InFlight;
	U32 FailedWrites;
	U32 Underruns;
	U64 AcceptedFrames;
	U64 CompletedFrames;
	U64 DiscardedFrames;
	U64 FailedFrames;
	BOOL Muted;
};

struct MixAppSettings
{
	char ID[USB2_MIXER_APP_ID_SIZE];

	U32 Gain;
	U32 Muted;
};

struct MixSlotSettings
{
	U32 Selected;
	U32 Gain;
	BOOL Muted;
};

struct MixStatus
{
	struct MixOutputStatus Outputs[MIX_LEGACY_OUTPUTS];
	struct MixStreamStatus Streams[MIX_STREAMS];
	struct MixSlotSettings Slots[MIX_STREAMS];
	struct MixAppSettings Apps[MIX_APP_COUNT];

	U32 Default;
	U32 ActiveDefault;
	U32 Epoch;
	U32 Master;
	U32 PausedDefault;
	U32 AutoOutputs;
	BOOL PauseOnLoss;
	BOOL Discover;
	// Keep the original status payload as the prefix for existing SDK clients.
	struct MixOutputStatus ExtraOutputs[MIX_OUTPUTS - MIX_LEGACY_OUTPUTS];
	struct MixOutputProgress OutputProgress[MIX_OUTPUTS];
	U32 ControlsVersion;
	U32 OutputLevel[MIX_OUTPUTS];
	BOOL MasterMuted;
	U32 MeterVersion;
	U32 OutputPeak[MIX_OUTPUTS];
	U32 ProgramPeak[MIX_STREAMS];
};

_Static_assert( sizeof( struct MixStatus ) <= MIX_MESSAGE_FRAMES * MIX_FRAME_BYTES,
	"Mixer status must fit in the existing message payload." );

static inline const struct MixOutputStatus *
Mix_StatusOutput( const struct MixStatus *status, U32 slot )
{
	return ( slot < MIX_LEGACY_OUTPUTS ? & status->Outputs[slot] : & status->ExtraOutputs[slot - MIX_LEGACY_OUTPUTS] );
}

struct MixConfig
{
	char IDs[MIX_OUTPUTS][AUDIO_ENDPOINT_ID_SIZE];

	U32 Version;
	U32 Default;
	U32 Master;
	U32 Selected[MIX_STREAMS];
	U32 Gain[MIX_STREAMS];
	U32 Muted;
	char LegacyAppIDs[MIX_STREAMS][USB2_MIXER_APP_ID_SIZE];
	U32 PauseOnLoss;
	U32 Discover;
	struct MixAppSettings Apps[MIX_APP_COUNT];
	U32 AutoOutputs;
	U32 OutputLevel[MIX_OUTPUTS];
};

struct MixClientInfo
{
	char Name[MIX_LABEL_SIZE];
	char AppID[USB2_MIXER_APP_ID_SIZE];
};

struct MixMessage
{
	struct Message Message;

	U32 Operation;
	U32 Stream;
	U32 Token;
	U32 Epoch;
	U32 GuardEpoch;
	U32 Revision;
	U32 Rate;
	U32 Frames;
	U32 Value;
	U32 Accepted;
	S32 Result;
	union
	{
		S16 Samples[MIX_MESSAGE_FRAMES][MIX_CHANNELS];
		struct MixStatus Status;
		struct MixClientInfo Client;
		struct USB2MixerRoute Route;
		struct USB2MixerProgress Progress;
		char ID[AUDIO_ENDPOINT_ID_SIZE];
	} Data;
};

struct MixExtendedMessage
{
	struct MixMessage Message;
	S16 Samples[MIX_EXTENDED_FRAMES - MIX_MESSAGE_FRAMES][MIX_CHANNELS];
};

_Static_assert( sizeof( struct MixExtendedMessage ) <= 0xffffU,
	"Extended PCM must fit in an Exec message." );

enum MixIOOperation
{
	MIX_IO_OPEN,
	MIX_IO_WRITE,
	MIX_IO_ABORT,
	MIX_IO_CLOSE,
	MIX_IO_STOP
};

struct MixIOWork
{
	struct Message Message;
	struct MixOutput *Output;

	enum MixIOOperation Operation;
};

struct MixWrite
{
	struct MixIOWork Work;
	struct AudioEndpointRequest Request;

	U32 Streams;
	U32 SourceFrames[MIX_ENGINE_STREAMS];
	U32 MasterPeak;
	U32 Started;
	BOOL Active;
	BOOL Replied;
	U8 PCM[MIX_OUTPUT_FRAMES * MIX_OUTPUT_FRAME_MAX_BYTES];
};

struct MixOutput
{
	struct MixOutputStatus Status;
	struct MixOutputProgress Progress;
	struct AudioEndpointRequest Request;
	struct MixWrite Writes[MIX_WRITES];

	U32 BatchSamples;
	U32 BatchPhase;
	U32 Encoding;
	U32 SampleBytes;
	U32 LastUse;
	U32 LastAttempt;
	U32 EmptyWrites;
	U32 Depth;
	U32 Active;
	U32 CloseState;
	U32 Level; // Attenuation from 100 percent, with the playback mute bit.
	U32 Peak;
	U32 PeakTick;
	BOOL DeviceVolume;
	BOOL Cancelling;
	BOOL Discovered;
	BOOL WasReady;
	BOOL PortScoped;
	BOOL NeedsSelection;
};

struct MixOutputOpen
{
	struct AudioEndpointRequest Request;

	char Name[AUDIO_ENDPOINT_NAME_SIZE];
	U32 Transport;
	U32 Rate;
	U32 Bits;
	U32 Encoding;
	U32 SampleBytes;
	U32 BatchSamples;
	U32 Depth;
	BOOL DeviceVolume;
};

struct MixFilter
{
	U32 SourceRate;
	U32 OutputRate;
	S16 Taps[MIX_FILTER_PHASES + 1U][MIX_FILTER_TAPS];
};

struct MixStream
{
	struct MixStreamStatus Status;
	struct MixMessage *Waiter;

	U32 WaitStarted;
	U32 RouteRevision;
	U32 LastClient;
	U32 Read;
	U32 History;
	U32 Phase;
	U32 Step;
	U32 StepRemainder;
	U32 PhaseRemainder;
	U32 TargetRate;
	U32 LastOutput;
	U32 RampFrames;
	S32 Gain;
	S32 TargetGain;
	U32 Peak;
	U32 PeakTick;
	enum MixStreamState State;
	BOOL Disrupted;
	struct MixFilter Filters[MIX_OUTPUTS];
	S16 Queue[MIX_QUEUE_FRAMES][MIX_CHANNELS];
};

struct MixIOWorker
{
	struct DeathMessage Death;
	struct MixIOWork Control;
	struct MsgPort *Commands;
	struct MsgPort *Replies;
	struct MixOutputOpen Prepared;

	S32 OpenError;
	BOOL Started;
};

struct MixServer
{
	struct MsgPort *Port;
	struct MsgPort *Replies;
	struct MsgPort *ScanReplies;
	struct MsgPort *IOReplies;
	struct MsgPort *IOExits;
	struct MsgPort *USBEvents;
	struct USB2AudioControlIFace *AudioControl;
	struct IORequest AudioRequest;
	struct TimeRequest Timer;
	struct MixOutput Outputs[MIX_OUTPUTS];
	struct MixIOWorker Workers[MIX_OUTPUTS];
	struct MixStream Streams[MIX_ENGINE_STREAMS];
	struct MixSlotSettings Slots[MIX_STREAMS];
	struct MixAppSettings Apps[MIX_APP_COUNT];

	PTR USBSubscription;
	U32 Default;
	U32 Master;
	BOOL MasterMuted;
	U32 PausedDefault;
	BOOL PauseOnLoss;
	BOOL Discover;
	BOOL Scanning;
	BOOL ScanOnUSBChange;
	U32 LastScan;
	U32 ScanInterval;
	U32 USBChangeTick;
	U32 Opening;
	U32 Tick;
	U32 NextToken;
	U32 DefaultRevision;
	U32 TestRevision;
	U32 Epoch;
	BOOL Closing;
};

// --

BOOL Mix_Exchange( struct MixMessage *message );
BOOL Mix_ExchangeSamples( struct MixExtendedMessage *request, const S16 *samples, U32 frames );
BOOL Mix_StatusExchange( struct MixMessage *message );
S32 Mix_RequestService( const struct AudioMixerStart *options );
BOOL Mix_EnsureService( const struct AudioMixerStart *options );
BOOL Mix_Send( struct MixMessage *message );
const char *Mix_ErrorText( S32 error );
S32 Mix_Preferences( struct MixMessage *message, BOOL compact );
S32 Mix_CheckOutput( const char *id );
S32 Mix_Serve( const struct MixConfig *config );
BOOL Mix_InitConfig( struct MixConfig *config, U32 count, char *const *ids );
BOOL Mix_LoadConfig( struct MixConfig *config );
BOOL Mix_SaveConfig( const struct MixStatus *status );
S32 Mix_OpenOutput( struct MsgPort *replies, struct MixOutputOpen *prepared, const char *id );
void Mix_AdoptOutput( struct MixOutput *output, const struct MixOutputOpen *prepared );
void Mix_BeginOpen( struct MixServer *server, struct MixOutput *output );
void Mix_DiscoverOutputs( struct MixServer *server );
U32 Mix_FindOutput( const struct MixServer *server, const char *id );
void Mix_CollectDiscovery( struct MixServer *server );
void Mix_FinishOpen( struct MixServer *server, struct MixOutput *output );
void Mix_StartUSBWatch( struct MixServer *server );
void Mix_CollectUSBEvents( struct MixServer *server );
void Mix_StopUSBWatch( struct MixServer *server );
void Mix_ReadSpeaker( struct MixServer *server );
BOOL Mix_SetSpeaker( struct MixServer *server, U32 operation, U32 value );
void Mix_ServiceOutput( struct MixServer *server, U32 route );
void Mix_ForgetStreamWrites( struct MixServer *server, U32 stream );
void Mix_RetireOutput( struct MixServer *server, U32 route, S32 error );
BOOL Mix_StartIO( struct MixServer *server );
void Mix_StopIO( struct MixServer *server );
void Mix_CollectIO( struct MixServer *server );
void Mix_QueueWrite( struct MixServer *server, struct MixOutput *output, struct MixWrite *write );
void Mix_QueueAbort( struct MixServer *server, struct MixOutput *output );
void Mix_QueueClose( struct MixServer *server, struct MixOutput *output, U32 state );
void Mix_DropRoute( struct MixServer *server, U32 route );
U32 Mix_ActiveRoute( const struct MixServer *server, const struct MixStream *stream );
BOOL Mix_USBSerialID( const char *id );
U32 Mix_FreeFrames( const struct MixStream *stream );
void Mix_GetStreamRoute( const struct MixServer *server, const struct MixStream *stream, struct USB2MixerRoute *result );
void Mix_StartWait( struct MixServer *server, struct MixStream *stream, struct MixMessage *message );
void Mix_ReplyWaiter( struct MixStream *stream, S32 result );
void Mix_UpdateWaiters( struct MixServer *server );
static inline BOOL
Mix_NeedsFilter( U32 sourceRate, U32 outputRate )
{
	// Skip conversions whose aliases would all be above 20 kHz.
	return ( ( sourceRate > outputRate ) && ( 2 * outputRate < sourceRate + 40000U ) );
}

const struct MixFilter *Mix_PrepareFilter( struct MixStream *stream, U32 route, U32 outputRate );
void Mix_FilterFrame( const struct MixStream *stream, const struct MixFilter *filter, S32 *values );
void Mix_RenderFrames( struct MixServer *server, struct MixOutput *output, struct MixWrite *write, U32 route, U32 frames, U32 mask );

#endif
