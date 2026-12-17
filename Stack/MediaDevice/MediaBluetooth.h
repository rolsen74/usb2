
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#ifndef STACK_MEDIADEVICE_BLUETOOTH_H
#define STACK_MEDIADEVICE_BLUETOOTH_H

#include "MediaDevice.h"
#include <devices/usb2audio.h>
#include <interfaces/bluetooth2.h>
#include <interfaces/bluetooth2audio.h>

#define MEDIA_BT_RATE 44100U
#define MEDIA_BT_RATE_ALT 48000U
#define MEDIA_BT_BATCH_US 16000U
#define MEDIA_BT_FRAME_BYTES 4U
#define MEDIA_BT_WAKE SIGBREAKF_CTRL_E

struct MediaBluetoothWrite
{
	struct IOStdReq *Request;
	U32 Copied;
	U32 EndFrame;
};

struct MediaBluetooth
{
	struct USB2MediaDevice *Base;
	struct Task *Worker;
	struct BT2AudioOutput Route;
	struct BTAudioRoute Audio;
	struct MediaBluetoothWrite Writes[AUDIO_MAX_QUEUED_WRITES];
	U32 Rate;
	U32 Count;
	U32 Frames;
	U32 SentFrames;
	U32 IdleFrames;
	BOOL Closing;
	BOOL Playing;
	BOOL Stopping;
	BOOL AbortingWrites;
	BOOL Draining;
};

SEC_CODE struct Bluetooth2IFace *MediaBluetooth_Interface( struct USB2MediaDevice *base, struct IORequest *io );
SEC_CODE void MediaBluetooth_Release( struct USB2MediaDevice *base, struct Bluetooth2IFace *bt, struct IORequest *io );
SEC_CODE BOOL MediaBluetooth_Route( struct USB2MediaDevice *base, struct BT2AudioOutput *route, BOOL *busy );
SEC_CODE BOOL MediaBluetooth_Adapter( struct USB2MediaDevice *base, struct Bluetooth2IFace *bt, const U8 *address,
	U32 *unit, BOOL *busy );
SEC_CODE void MediaBluetooth_Endpoint( struct USB2MediaDevice *base, const struct BT2AudioOutput *route,
	struct AudioEndpoint *endpoint, BOOL busy );
SEC_CODE S32 MediaBluetooth_Worker( void );
SEC_CODE BOOL MediaBluetooth_Queue( struct MediaBluetooth *stream, struct IOStdReq *request );
SEC_CODE void MediaBluetooth_Reply( struct MediaBluetooth *stream, U32 index, S8 error );
SEC_CODE void MediaBluetooth_Stop( struct MediaBluetooth *stream );

#endif
