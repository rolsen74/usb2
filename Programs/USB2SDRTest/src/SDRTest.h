#ifndef USB2_SDR_TEST_H
#define USB2_SDR_TEST_H

#include <dos/dos.h>
#include <proto/usb2.h>
#include <devices/usb2sdr.h>
#include "../../../Drivers/SDR/src/FM.h"

#define SDR_MAX_CAPTURE_SECONDS	5U

S32 SDR_CaptureIQ( struct USB2_Register *reg, U8 endpoint, const struct SDRTuning *tuning, U8 *samples, U32 bytes );
S32 SDR_RecordIQ( struct USB2_Register *reg, U8 endpoint, const struct SDRTuning *tuning, const char *path, U64 bytes );
S32 SDR_SaveIQ( const char *path, const U8 *samples, U32 bytes );
S32 SDR_WriteFM( const char *path, const U8 *iq, BPTR input, U64 bytes, U32 sampleRate );
S32 SDR_DecodeFM( const char *inputPath, const char *outputPath, U32 sampleRate );

#endif
