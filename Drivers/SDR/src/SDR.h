#ifndef USB2_SDR_INTERNAL_H
#define USB2_SDR_INTERNAL_H

#include <proto/usb2.h>
#include <devices/usb2sdr.h>

#define SDR_CLOCK_HZ		28800000U
#define SDR_IF_HZ		3570000U

enum SDRBoard
{
	SDR_BOARD_STANDARD,
	SDR_BOARD_BLOG_V4,
	SDR_BOARD_BLOG_V4_LITE,
};

S32 SDR_Control( struct USB2_EPResource *control, U16 address, U16 index, U8 *data, U16 length );
S32 SDR_WriteRegister( struct USB2_EPResource *control, U16 address, U16 index, U16 value, U16 length );
S32 SDR_WriteDemod( struct USB2_EPResource *control, U8 page, U8 reg, U16 value, U16 length );
S32 SDR_SetI2CGate( struct USB2_EPResource *control, S32 enabled );
S32 SDR_PowerOn( struct USB2_EPResource *control );
S32 SDR_PowerOff( struct USB2_EPResource *control );
S32 SDR_R820T_Tune( struct USB2_EPResource *control, const struct SDRTuning *tuning, U32 intermediate, enum SDRBoard board );
S32 SDR_R820T_Standby( struct USB2_EPResource *control, U8 address );
S32 SDR_ConfigureIQ( struct USB2_EPResource *control, const struct SDRTuning *tuning, U32 intermediate );
U8 SDR_FindBulkIn( const U8 *config, U32 size, U32 interface );
S32 SDR_HoldFIFO( struct USB2_EPResource *control, S32 reset );
struct USB2_EPResource *SDR_OpenIQ( struct USB2_Register *reg, U8 endpoint, const struct SDRTuning *tuning, U32 requests );
S32 SDR_CloseIQ( struct USB2_EPResource *control, struct USB2_EPResource *bulk, U8 address, U32 requests, S32 stalled );
S32 SDR_DrainIQ( struct USB2_EPResource *bulk, U32 requests );
S32 SDR_RestartIQ( struct USB2_EPResource *control, struct USB2_EPResource *bulk, U32 requests );
S32 SDR_ReceiverDetached( struct USB2_Register *reg );

struct SDRIQStatus
{
	const char *Failure;
	U32 RepeatedBytes;
	S32 USBError;
	U32 Actual;
	U32 Wanted;
};

U32 SDR_RepeatedIQ( const U8 *samples, U32 bytes );
void SDR_ReportRepeatedIQ( const struct USB2_Register *reg, U8 endpoint, const struct SDRTuning *tuning,
	const U8 *samples, U32 period, U64 offset, U32 actual, U32 requested );
S32 SDR_StreamIQStatus( struct USB2_Register *reg, U8 endpoint, const struct SDRTuning *tuning,
	U64 bytes, SDR_IQSink sink, PTR context, struct SDRIQStatus *status );

#define SDR_FM_DECIMATION	4U

#endif
