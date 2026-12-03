/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef DEVICES_USB2VIDEO_H
#define DEVICES_USB2VIDEO_H

#include <devices/usb2.h>

#define VIDEO_DEVICE_NAME "usb2video.device"
#define VIDEO_DEVICE_VERSION 1
#define VIDEO_DEVICE_REVISION 15
#define VIDEO_UNIT_LIST_REVISION 5
#define VIDEO_RECONNECT_REVISION 9
#define VIDEO_DEVICE_ID VIDEO_DEVICE_NAME " 1.15 (3.12.2026)"
#define VIDEO_FRAME_TIMEOUT_SECONDS 10
#define VIDEO_ERR_FRAME_TIMEOUT (-45)
#define VIDEO_ERR_FORMAT_CHANGED (-46)
#define VIDEO_MAX_UNITS 16
#define VIDEO_CMD_QUERY 0x8000
// io_Offset selects a mode. Mode 0 selects the default negotiated at attachment.
// GET_MODE returns a VideoFormat. SET_MODE takes no buffer.
#define VIDEO_CMD_GET_MODE 0x8001
#define VIDEO_CMD_SET_MODE 0x8002
// Stop capture and keep the selected mode for the next CMD_READ. Takes no buffer.
#define VIDEO_CMD_STOP 0x8003
// Query the required bytes per isochronous USB buffer in io_Actual. Bulk modes return zero.
#define VIDEO_CMD_GET_ISO_BUFFER_SIZE 0x8004
// Register three caller-owned USB buffers before capture. The original two-buffer
// request length is also accepted. Keep the buffers until STOP replies.
#define VIDEO_CMD_SET_ISO_BUFFERS 0x8005
// Returns the current or most recent capture counters in a VideoCaptureStats.
// The original five-counter buffer is also accepted.
#define VIDEO_CMD_GET_CAPTURE_STATS 0x8006
// Read the signed UVC brightness into an S32. Requires an idle unit.
#define VIDEO_CMD_GET_BRIGHTNESS 0x8007
// Read the unsigned UVC contrast into a U32. Requires an idle unit.
#define VIDEO_CMD_GET_CONTRAST 0x8008
// Read the unsigned UVC gain into a U32. Requires an idle unit.
#define VIDEO_CMD_GET_GAIN 0x8009
// Read the unsigned UVC saturation into a U32. Requires an idle unit.
#define VIDEO_CMD_GET_SATURATION 0x800a
// Read the unsigned UVC sharpness into a U32. Requires an idle unit.
#define VIDEO_CMD_GET_SHARPNESS 0x800b
// Metadata for the last successful CMD_READ. Invalidated at stop or mode change.
#define VIDEO_CMD_GET_FRAME_INFO 0x800c
#define VIDEO_CMD_GET_STREAM_ERROR 0x800d
// VideoControl entity request. Request is the UVC bRequest value.
#define VIDEO_CMD_VC_CONTROL 0x800e
// Wait for one VideoControl Interrupt IN event in a caller-supplied byte buffer.
#define VIDEO_CMD_READ_STATUS 0x800f
// Request the current frame interval from io_Offset in 100 ns units while idle. Query the actual interval.
#define VIDEO_CMD_SET_INTERVAL 0x8010
#define VIDEO_CMD_GET_FORMAT_CHANGE 0x8011
// Prepare a same-size Method 2 still while idle and trigger it while streaming.
#define VIDEO_CMD_PREPARE_STILL 0x8012
#define VIDEO_CMD_TRIGGER_STILL 0x8013
#define VIDEO_CONTROL_MAX_DATA 64
#define VIDEO_CONTROL_ERROR_UNKNOWN 255
#define VIDEO_FRAME_VALID 1U
#define VIDEO_FRAME_PTS 2U
#define VIDEO_FRAME_SCR 4U
#define VIDEO_FRAME_STILL 8U
#define VIDEO_ISO_BUFFERS 3
#define VIDEO_FORMAT_MJPEG 1
#define VIDEO_FORMAT_YUY2 2
#define VIDEO_FORMAT_NV12 3
#define VIDEO_FORMAT_H264 4

struct VideoControlRequest
{
	U8 Entity;
	U8 Selector;
	U8 Request;
	U8 Length;
	U8 RequestError;
	U8 Data[VIDEO_CONTROL_MAX_DATA];
};

struct VideoFormatChange
{
	U32 FormatIndex;
	U32 FrameIndex;
	U32 FrameInterval;
	U32 MaxFrameSize;
	U32 MaxPayloadSize;
};

struct VideoFrameInfo
{
	U32 Flags;
	U32 PresentationTime;
	U32 SourceClock;
	U32 ClockFrequency;
	U16 SourceSOF;
	U8 ColorPrimaries;
	U8 TransferCharacteristics;
	U8 MatrixCoefficients;
	U8 InterlaceFlags;
	U8 StreamError;
};

struct VideoIsoBuffers
{
	U32 Size;
	PTR Buffer[VIDEO_ISO_BUFFERS];
};

struct VideoCaptureStats
{
	U32 DeliveredFrames;
	U32 IsoBatches;
	U32 IsoBatchGaps;
	U32 IsoPacketErrors;
	U32 FrameLengthErrors;
	U32 PayloadFrameStarts;
	U32 InvalidPayloadHeaders;
	U32 PayloadErrorFlags;
	U32 FrameInterval;
	U32 LinkSpeed; // USBSPEED value, or ~0U if unavailable.
	U32 IsoServiceUS;
	U32 IsoBatchPackets;
};

struct VideoFormat
{
	U32 Format;
	U32 Width;
	U32 Height;
	U32 MaxFrameSize;
	U32 FrameInterval;
	U32 VendorID;
	U32 DeviceID;
};

#endif
