
#ifndef USB2_TMC_H
#define USB2_TMC_H

#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/usb2.h>
#include <string.h>

#define TMC_SUBCLASS     3
#define TMC_HEADER       12U
#define TMC_BUFFER       4096U
#define TMC_RESPONSE_MAX ( 1024U * 1024U )
#define TMC_TIMEOUT      5000000U
#define TMC_MSG_OUT      1
#define TMC_MSG_IN       2
#define TMC_EOM          1
#define TMC_TERMCHAR     2
#define TMC_NO_TERMCHAR  (-1)
#define TMC_LISTEN_ONLY  1
#define TMC_TALK_ONLY    2
#define TMC_CAN_IDENTIFY 4
#define TMC_CAN_TERMCHAR 1
#define TMC_GET_CAPABILITIES 7
#define TMC_INDICATOR_PULSE 64
#define TMC_STATUS_SUCCESS 1
#define TMC_INTERFACE ( REQTYPE_Class | REQTYPE_Interface )
#define TMC_ENDPOINT ( REQTYPE_Class | REQTYPE_EndPoint )

struct TMCTarget
{
	struct USB2_Interface Interface;
	U8 Protocol;
	U8 InAddress;
	U8 OutAddress;
};

struct TMCDevice
{
	struct USB2_Register *Reg;
	struct USB2_EPResource *In;
	struct USB2_EPResource *Out;

	U16 Interface;
	U8 InAddress;
	U8 OutAddress;
	USB2_ID InterfaceID;
	U8 InterfaceCaps;
	U8 DeviceCaps;
};

BOOL TMC_Find( U32 index, struct TMCTarget *target );
BOOL TMC_Open( struct TMCDevice *device, struct TMCTarget *target );
void TMC_Close( struct TMCDevice *device );
// Returns the first reply byte or a negative I/O error.
S32 TMC_Control( struct TMCDevice *device, U8 type, U8 request, U16 value, U16 index,
	U8 *reply, U16 size, U32 timeout );
BOOL TMC_Identify( struct TMCDevice *device );
BOOL TMC_Clear( struct TMCDevice *device );
void TMC_Recover( struct TMCDevice *device, BOOL read, U8 tag, S32 error );
// Returns the byte count or a negative I/O error.
S32 TMC_Bulk( struct USB2_EPResource *endpoint, BOOL read, U32 size, U32 timeout );
BOOL TMC_Write( struct TMCDevice *device, const char *command, U32 length );
BOOL TMC_Read( struct TMCDevice *device, BPTR output, S32 termchar );
U32 TMC_TimeLeft( U64 deadline );
U64 TMC_Now( void );
U8 TMC_NextTag( struct TMCDevice *device );
void TMC_RequestIn( U8 *buffer, U8 tag, U32 length, S32 termchar );
void TMC_Header( U8 *buffer, U8 message, U8 tag, U32 length, U8 attributes );
BOOL TMC_CheckReply( const U8 *buffer, U32 actual, U8 tag, U32 wanted, U32 *length, U8 *attributes );

#endif
