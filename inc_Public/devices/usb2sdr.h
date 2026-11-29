/* SPDX-License-Identifier: GPL-3.0-or-later */

#ifndef DEVICES_USB2SDR_H
#define DEVICES_USB2SDR_H

#include <devices/usb2.h>

#define SDR_R820T_ADDRESS 0x34
#define SDR_R828D_ADDRESS 0x74
#define SDR_SAMPLE_RATE 1024000U
#define SDR_MIN_SAMPLE_RATE 1024000U
#define SDR_MAX_SAMPLE_RATE 2400000U
#define SDR_MIN_HZ 25000000U
#define SDR_MAX_HZ 1700000000U

struct SDRTuning
{
	U32 Frequency;  // Center frequency in Hz.
	U32 SampleRate; // Complex samples per second, divisible by four.
	U32 Bandwidth;  // 0 (default), 6000000, 7000000, or 8000000 Hz.
	S32 Gain;       // -1 for automatic or 0 to 496 in tenths of a dB.
	S32 PPM;        // Oscillator correction, -200 to 200.
	U8 TunerAddress;
};

typedef S32 ( *SDR_IQSink )( PTR context, const U8 *iq, U32 bytes );

// The index includes occupied receivers. The descriptor contains little-endian USB fields.
S32 SDR_FindReceiver( U32 index, struct USB2_Interface *interface, struct USB2_Device_Desc *descriptor );
U8 SDR_ReceiverEndpoint( struct USB2_Register *reg );
S32 SDR_ValidTuning( const struct SDRTuning *tuning );
S32 SDR_ProbeTuner( struct USB2_EPResource *control, U8 *tunerAddress );

// Call on the task that owns the USB2 registration. The caller defines IUSB2
// and holds an exclusive claim on vendor interface 0 throughout the call.
// A zero length streams until Ctrl+C. The sink consumes unsigned 8-bit I/Q
// pairs synchronously; returning FALSE stops reception with RETURN_FAIL.
// The buffer is valid for the duration of the callback. Ctrl+C ends indefinite
// reads normally. A completed capture returns RETURN_OK or RETURN_WARN if
// shutdown had an error or the samples contained an exact repeating pattern.
// Early cancellation of a finite read returns RETURN_FAIL.
S32 SDR_StreamIQ( struct USB2_Register *reg, U8 endpoint, const struct SDRTuning *tuning,
	U64 bytes, SDR_IQSink sink, PTR context );

#endif
