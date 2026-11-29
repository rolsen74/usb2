
#ifndef USB2_TMC_H
#define USB2_TMC_H

#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/usb2.h>
#include <string.h>

#define TMC_SUBCLASS     3
#define TMC_HEADER       12U
#define TMC_BUFFER       4096U
#define TMC_READ_SIZE    4000U
#define TMC_RESPONSE_MAX ( 1024U * 1024U )
#define TMC_TIMEOUT      5000000U
#define TMC_MSG_OUT      1
#define TMC_MSG_IN       2
#define TMC_EOM          1

struct TMCDevice
{
	struct USB2_Register *Reg;
	struct USB2_EPResource *In;
	struct USB2_EPResource *Out;

	U8 Tag;
};

BOOL TMC_Find( U32 index, struct USB2_Interface *ifc, U8 *protocol );
BOOL TMC_Open( struct TMCDevice *device, struct USB2_Interface *ifc );
void TMC_Close( struct TMCDevice *device );
BOOL TMC_Write( struct TMCDevice *device, const char *command, U32 length );
BOOL TMC_Read( struct TMCDevice *device, BPTR output );
void TMC_Header( U8 *buffer, U8 message, U8 tag, U32 length, U8 attributes );
BOOL TMC_CheckReply( const U8 *buffer, U32 actual, U8 tag, U32 wanted, U32 *length );

#endif
