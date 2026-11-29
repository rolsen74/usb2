
#ifndef USB2_U2F_H
#define USB2_U2F_H

#include <interfaces/timer.h>
#include <proto/usb2.h>

extern struct TimerIFace *IU2FTimer;

#define U2F_REPORT_SIZE 64U
#define U2F_PAYLOAD_MAX ( 57U + 128U * 59U )
#define U2F_PING        0x81
#define U2F_MSG         0x83
#define U2F_INIT        0x86
#define U2F_KEEPALIVE   0xbb
#define U2F_ERROR       0xbf

struct U2FDevice
{
	struct USB2_Register *Reg;
	struct USB2_EPResource *In;
	struct USB2_EPResource *Out;

	U8 Channel[4];
};

BOOL U2F_Open( struct U2FDevice *device, struct USB2_Interface *ifc );
void U2F_Close( struct U2FDevice *device );
BOOL U2F_Report( struct U2FDevice *device, BOOL read, U8 *report, U32 timeout );
BOOL U2F_Exchange( struct U2FDevice *device, U8 command, U8 *data, U32 length, U32 *reply );
BOOL U2F_Initialize( struct U2FDevice *device, U8 *data );

#endif
