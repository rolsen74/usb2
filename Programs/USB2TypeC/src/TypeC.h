#ifndef USB2_TYPEC_H
#define USB2_TYPEC_H

#include <stdint.h>

#ifdef __amigaos4__
#include <devices/usb2.h>
#else
typedef uint8_t U8;
typedef uint16_t U16;
typedef uint32_t U32;
typedef uint64_t U64;
typedef int32_t S32;
#endif

#define CCG_INTERRUPT 0x0006
#define CCG_UCSI_EVENT 0x80

enum
{
	UCSI_OK,
	UCSI_IO,
	UCSI_TIMEOUT,
	UCSI_UNSUPPORTED,
	UCSI_REJECTED,
	UCSI_PROTOCOL,
	UCSI_UNAVAILABLE
};

struct UCSI
{
	void *Context;
	S32 (*Read)( void *, U16, U8 *, U32 );
	S32 (*Write)( void *, U16, U8 *, U32 );
	void (*Delay)( void * );
	U8 Response[16];
	U32 Length;
	U32 Connectors;
	U32 Features;
	U32 AltModes;
};

struct UCSICable
{
	U32 Speed;
	U32 CurrentMa;
	U8 SpeedUnit;
	U8 Plug;
	U8 VBUS;
	U8 Active;
	U8 ConfigurableDirection;
	U8 AltModes;
	U8 Latency;
};

S32 CCG_Start( struct UCSI *ucsi );
S32 UCSI_Command( struct UCSI *ucsi, U64 command );
S32 UCSI_Start( struct UCSI *ucsi, S32 initialize );
S32 UCSI_Status( struct UCSI *ucsi, U32 connector, U32 *status, U32 *rdo );
S32 UCSI_Cable( struct UCSI *ucsi, U32 connector, struct UCSICable *cable );
S32 UCSI_Role( struct UCSI *ucsi, U32 connector, S32 source );
S32 UCSI_GetMode( struct UCSI *ucsi, U32 connector, U32 partner, U32 index );
S32 UCSI_DisplayPort( struct UCSI *ucsi, U32 connector, U32 index, U32 pins );
U32 UCSI_ReadLE( const U8 *bytes, U32 length );

#endif
