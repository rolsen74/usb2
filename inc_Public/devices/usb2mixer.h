
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#ifndef DEVICES_USB2MIXER_H
#define DEVICES_USB2MIXER_H

#include <devices/usb2audio.h>

// --

// Native PCM client for the playback mixer in usb2audio.device.
#define USB2_MIXER_APP_ID_SIZE 48U
#define USB2_MIXER_NAME_SIZE 64U
#define USB2_MIXER_SAMPLE_MIN_RATE 8000U
#define USB2_MIXER_SAMPLE_MAX_RATE 192000U
#define USB2_MIXER_MAX_WRITE_FRAMES 4096U
#define USB2_MIXER_WAIT_WRITABLE ( 1U << 0 )
#define USB2_MIXER_WAIT_ROUTE ( 1U << 1 )
#define USB2_MIXER_WAIT_DRAIN ( 1U << 2 )

struct USB2Mixer;

enum USB2MixerOutputState
{
	USB2_MIXER_OUTPUT_UNAVAILABLE,
	USB2_MIXER_OUTPUT_IDLE,
	USB2_MIXER_OUTPUT_CHECKING,
	USB2_MIXER_OUTPUT_READY,
	USB2_MIXER_OUTPUT_BUSY
};

struct USB2MixerOutput
{
	char ID[AUDIO_ENDPOINT_ID_SIZE];
	char Name[AUDIO_ENDPOINT_NAME_SIZE];
	U32 Rate;
	U32 Bits;
	U32 State;
};

struct USB2MixerRoute
{
	char Selected[AUDIO_ENDPOINT_ID_SIZE];
	char Active[AUDIO_ENDPOINT_ID_SIZE];
};

struct USB2MixerProgress
{
	U64 Accepted;
	U64 Completed;
	U64 Discarded;
	U64 Failed;
	U32 Queued;
	U32 WritesInFlight;
	U32 Underruns;
};

struct USB2MixerEvent
{
	struct USB2MixerRoute Route;
	U32 Changes;
	U32 Writable;
};

enum USB2MixerResult
{
	USB2_MIXER_OK,
	USB2_MIXER_RETRY,
	USB2_MIXER_UNAVAILABLE,
	USB2_MIXER_BUSY,
	USB2_MIXER_INVALID,
	USB2_MIXER_DROPPED,
	USB2_MIXER_SHUTDOWN,
	USB2_MIXER_NO_SERVER,
	USB2_MIXER_NO_MEMORY,
	USB2_MIXER_STALE,
	USB2_MIXER_SUPERSEDED
};

// --

// Lists the service's configured playback outputs, without opening a stream.
// Count reports the total, even if capacity allows only a prefix or is zero.
S32 USB2Mixer_ListOutputs( struct USB2MixerOutput *outputs, U32 capacity, U32 *count );
// All calls for a handle must run on its owning task. The server may release
// a stream after ten seconds without a request. Close inactive player handles.
// A DOS process requests mixer startup if the service is down.
S32 USB2Mixer_Open( struct USB2Mixer **client, const char *appID, const char *name, U32 rate );
// Native signed PCM16 stereo, interleaved left/right. Accepted frames are copied.
// Each call accepts up to USB2_MIXER_MAX_WRITE_FRAMES. Older services accept
// up to 2048 frames. Retry any remainder.
// Playback starts once one output batch is buffered, or on drain for short audio.
S32 USB2Mixer_Queue( struct USB2Mixer *client, const S16 *samples, U32 frames, U32 *accepted );
// NULL follows the system output. Use a configured USB2Audio endpoint ID otherwise.
// Retry while a destination is opening. The prior route stays active until ready.
// SUPERSEDED means another route request canceled this attempt.
S32 USB2Mixer_SelectOutput( struct USB2Mixer *client, const char *id );
// An empty Selected follows the system output. An empty Active means no output.
S32 USB2Mixer_GetRoute( struct USB2Mixer *client, struct USB2MixerRoute *route );
// Reports source frames. Completion describes backend writes, not audible position.
// A short, timed-out or failed write counts as failed for each contributing stream.
// WritesInFlight counts writes still pending for this stream. A timed-out driver
// may still hold its write buffers after the service has reported their failure.
// Underruns count interruptions while the stream was playing and awaiting more PCM.
S32 USB2Mixer_GetProgress( struct USB2Mixer *client, struct USB2MixerProgress *progress );
// Waits for the requested conditions or until the next service timer tick.
// Initialize Event to zero before first use. For ROUTE, its previous Route is
// compared to the new route. Changes is zero on timeout. Writable is in frames
// and is reported only when requested.
// DRAIN applies while USB2Mixer_Drain or USB2Mixer_Flush is in progress.
S32 USB2Mixer_Wait( struct USB2Mixer *client, U32 interests, struct USB2MixerEvent *event );
// Begins the same wait without blocking the caller. A NULL previous route
// starts watching from an empty route. Other stream calls can proceed.
S32 USB2Mixer_BeginWait( struct USB2Mixer *client, U32 interests, const struct USB2MixerRoute *previous );
// While a wait is pending, include this mask in the task's Exec Wait mask.
U32 USB2Mixer_WaitMask( const struct USB2Mixer *client );
// Returns RETRY while the event reply is pending.
S32 USB2Mixer_FinishWait( struct USB2Mixer *client, struct USB2MixerEvent *event );
// Poll until complete. DROPPED reports discarded or failed audio in this segment.
// Queueing can resume after a successful Flush.
S32 USB2Mixer_Drain( struct USB2Mixer *client );
// Discards queued PCM for this stream. Poll until the backend writes that
// already include this stream retire, using WAIT_DRAIN after RETRY if desired.
// On OK, queueing can resume with the same route, gain and cumulative progress.
// Older servers return INVALID.
S32 USB2Mixer_Flush( struct USB2Mixer *client );
// Discards frames still queued for this stream and releases the client handle.
void USB2Mixer_Close( struct USB2Mixer *client );

#endif
