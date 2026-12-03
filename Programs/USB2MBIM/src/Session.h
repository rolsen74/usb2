#ifndef USB2_MBIM_SESSION_H
#define USB2_MBIM_SESSION_H

#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/usb2.h>
#include <devices/timer.h>
#include <interfaces/timer.h>

#include <string.h>

// --

#define MBIM_CONTROL_MIN 64U
#define MBIM_IP_INFO_SIZE 60U
#define MBIM_CONTROL_MAX 4096U
#define MBIM_LOGICAL_BUFFER 65536U
#define MBIM_OPEN 1U
#define MBIM_CLOSE 2U
#define MBIM_COMMAND 3U
#define MBIM_COMMAND_DONE 0x80000003U
#define MBIM_FUNCTION_ERROR 0x80000004U
#define MBIM_COMMAND_HEADER 48U
#define MBIM_SIGNAL_INFO_SIZE 20U
#define MBIM_PACKET_SERVICE_INFO_SIZE 28U
#define MBIM_PACKET_STATISTICS_INFO_SIZE 48U
#define MBIM_SUBSCRIBER_READY_INFO_SIZE 28U
#define MBIM_REGISTER_INFO_SIZE 48U
#define MBIM_PROVIDER_INFO_SIZE 32U
#define MBIM_DEVICE_SERVICES_HEADER 8U
#define MBIM_DEVICE_SERVICE_REF_SIZE 8U
#define MBIM_DEVICE_SERVICE_SIZE 28U
#define MBIM_PIN_INFO_SIZE 12U
#define MBIM_PIN_MAX_DIGITS 8U
#define MBIM_PIN_SET_HEADER 24U
#define MBIM_PIN_DESC_SIZE 16U
#define MBIM_PIN_DESC_COUNT 10U
#define MBIM_PIN_LIST_INFO_SIZE ( MBIM_PIN_DESC_SIZE * MBIM_PIN_DESC_COUNT )

enum MBIMProbeMode
{
	MBIM_PROBE_CAPABILITIES,
	MBIM_PROBE_RADIO,
	MBIM_PROBE_SIGNAL,
	MBIM_PROBE_PACKET_SERVICE,
	MBIM_PROBE_PACKET_STATISTICS,
	MBIM_PROBE_SUBSCRIBER_READY,
	MBIM_PROBE_PIN,
	MBIM_PROBE_UNLOCK_PIN,
	MBIM_PROBE_REGISTER,
	MBIM_PROBE_PIN_LIST,
	MBIM_PROBE_HOME_PROVIDER,
	MBIM_PROBE_DEVICE_SERVICES,
	MBIM_PROBE_PREFERRED_PROVIDERS,
	MBIM_PROBE_RADIO_ON,
	MBIM_PROBE_RADIO_OFF,
	MBIM_PROBE_SMS_CONFIGURATION,
	MBIM_PROBE_IPV4_CONFIGURATION,
	MBIM_PROBE_IPV6_CONFIGURATION,
	MBIM_PROBE_VISIBLE_PROVIDERS,
	MBIM_PROBE_PROVISIONED_CONTEXTS,
	MBIM_PROBE_PACKET_FILTERS
};

struct Session
{
	struct USB2_Register *Registration;
	struct USB2_EPResource *Notify;
	struct TimerIFace *Clock;
	struct TimeRequest *Timer;
	U8 *Fragment;
	U32 Transaction;
	U32 PendingResponses;
	U16 Interface;
	U16 Size;
};

BOOL MBIM_GetAlternate( struct Session *session, U8 *alternate );
S32 MBIM_StreamTool( int argc, char **argv );
U32 MBIM_Response( struct Session *session, U8 *buffer, U32 type, U32 transaction, BOOL scan );
BOOL MBIM_Exchange( struct Session *session, U8 *buffer, U32 type, U16 size, U32 transaction );
S32 MBIM_Probe( struct USB2_Interface *ifc, U16 size, U8 alternate, enum MBIMProbeMode mode, U32 session_id );

BOOL MBIM_UnlockPIN( struct Session *session, U8 *buffer );
U32 MBIM_PinCommand( struct Session *session, U8 *buffer, const U8 *info, U16 size, U32 *status );

// --

static inline U32
Get32( const U8 *data )
{
	return ( data[0] | ( (U32) data[1] << 8 ) | ( (U32) data[2] << 16 ) | ( (U32) data[3] << 24 ) );
}

// --

static inline void
Put32( U8 *data, U32 value )
{
	data[0] = value;
	data[1] = value >> 8;
	data[2] = value >> 16;
	data[3] = value >> 24;
}

// --

#endif
