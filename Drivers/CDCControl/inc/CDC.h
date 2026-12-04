
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef USB2_CDC_CONTROL_H
#define USB2_CDC_CONTROL_H

#include <proto/exec.h>
#include <interfaces/usb2.h>
#include <interfaces/usb2cdc.h>
#include "../../../inc_Private/usb2_cdc_isdn.h"

#define CDC_TIMEOUT 2000000U
#define CDC_ISO_MAX_WAIT 30000000U
#define CDC_ISO_QUEUE_DEPTH 2
#define CDC_ISO_STREAM_DEPTH 4
#define CDC_OBEX_HEADER_SIZE 3
#define CDC_CAPI_PREFIX_SIZE 18
#define CDC_DIRECT_LINE_PULSE 0x01
#define CDC_DIRECT_LINE_AUX 0x02
#define CDC_NOTICE_ENDPOINTS 16
#define CDC_ATM_CELL_SIZE 53
#define CDC_ATM_SET_FORMAT 0x50
#define CDC_ATM_SET_VC 0x52
struct CDCISDNEndpoint
{
	U32 Period;
	U16 Stride;
	U16 Capacity;
	U8 Type;
	U8 Address;
	U8 SinglePacket;
};

struct CDCISDNEndpoints
{
	struct CDCISDNEndpoint In;
	struct CDCISDNEndpoint Out;
};

struct CDCISOTransfer
{
	struct USB2_IORequest *IO;
	U8 *Record;
	U32 Payload;
	U16 Lengths[ USB2_CDC_MAX_ISO_PACKETS ];
};

struct CDCISOQueue
{
	struct CDCISOTransfer Slots[ CDC_ISO_QUEUE_DEPTH ];
	struct USB2_EPResource *Resource;
	const struct CDCISDNEndpoint *Endpoint;
	U64 Next;
	U64 Completed;
	S32 Read;
};

struct CDCATMFramer
{
	U8 *Record;
	U32 Limit;
	U32 Size;
	U8 Format;
	U8 Sync;
};

struct CDCISOStream
{
	struct SignalSemaphore Lock;
	struct Task *Client;
	struct Task *Worker;
	struct USB2_CDCISOStream Callbacks;

	U8 *Records;
	U64 Produced;
	U64 Completed;
	U32 InSize;
	U32 ATMCapacity;
	U32 ATMLimit;
	U8 ATMFormat;
	U32 OutSize;
	U32 ClientBit;
	U32 WorkerBit;
	S32 End;
	S32 Error;
};

struct CDCDriver
{
	struct Library Library;
	struct SignalSemaphore Lock;
	struct List Devices;
};

struct CDCChannel
{
	struct CDCChannel *Next;
	struct USB2_Interface *Interface;
	struct USB2_EPResource *In;
	struct USB2_EPResource *Out;
	U32 ReadOffset;
	U32 ReadSize;
	U32 CAPISize;
	U8 *ATMRecord;
	U8 *ATMISORecord;
	U32 ATMSize;
	U16 OBEXSize;
	U16 WrapperSize;
	U8 WrapperHeader[USB2_CDC_WRAPPER_HEADER_SIZE];
	U8 ISDNReadMode;
	U8 ISDNWrapperFault;
	U8 ATMCell[CDC_ATM_CELL_SIZE];
	U8 OBEXHeader[CDC_OBEX_HEADER_SIZE];
	U8 CAPIPrefix[CDC_CAPI_PREFIX_SIZE];
	U8 CAPIPrefixSize;
	U8 Number;
	U8 Alternate;
	U8 ATMShort;
	U8 ATMReady;
	U8 ATMPaused;
	struct CDCATMFramer ATMFramer;
	U32 ATMISOOffset;
	U8 ATMISOStream;
	U8 ATMISORaw;
	U8 Closing;
};

struct CDCNotice
{
	U8 *Data;
	U32 Size;
	U32 Received;
};

struct CDCInterface
{
	struct Node Node;
	struct USB2_CDCInfo Info;
	struct USB2IFace *USB;
	struct USB2_Register *Registration;
	struct MsgPort *Commands;
	struct CDCChannel *Channels;
	struct CDCNotice Notices[ CDC_NOTICE_ENDPOINTS ];
	struct CDCISDNTopology ISDN;
	U8 DataMembers[ USB2_CDC_MEMBER_COUNT ];
	U8 *Config;
	U32 ConfigSize;
	U16 MaxCommand;
	U16 ManagementEndpoint;
	U16 ATMType2Limit;
	U16 ATMType3Limit;
	U8 ATMFormats;
	U8 ATMStatistics;
	U8 ATMFormat;
	U8 ATMVirtualCircuit;
	U8 TelephoneModes;
	U8 TelephoneStates;
	U8 TelephoneRingers;
	U8 DirectLineCapabilities;
	S32 CAPIOutOfSync;
	S32 CAPIReadPending;
	S32 Stopped;
	S32 Detached;
};

struct CDCRequest
{
	struct Message Message;
	struct USB2_CDCCommand Command;
	struct CDCISOStream *Stream;
	struct SignalSemaphore CancelLock;
	struct Task *ReadWorker;
	U32 ReadWorkerBit;
	S32 Cancelled;
	U8 *Data;
	U32 Length;
	U32 Actual;
	S32 Result;
};

struct CDCControlRule
{
	U8 SubClass;
	U8 Operation;
	U8 Request;
	U16 Minimum;
	U16 Maximum;
	U16 MaxValue;
};

U32 CDC_Entry( struct USB2DriverIFace *Self, struct USB2_DriverMessage *msg );
U32 CDC_GetInterfaces( struct USB2CDCIFace *Self, struct USB2_CDCInfo *entries, U32 capacity );
S32 CDC_Control( struct USB2CDCIFace *Self, const struct USB2_CDCInfo *target,
	const struct USB2_CDCCommand *command, U8 *data, U32 length, U32 *actual );
S32 CDC_Submit( struct USB2CDCIFace *Self, const struct USB2_CDCInfo *target, struct CDCRequest *request );
S32 CDC_CheckStop( struct CDCInterface *cdc );
S32 CDC_Data( struct CDCInterface *cdc, struct CDCRequest *request );
S32 CDC_Idle( struct CDCInterface *cdc );
S32 CDC_ReadWrapper( struct CDCInterface *cdc, struct CDCChannel *channel, struct CDCRequest *request );
S32 CDC_ReadOBEX( struct CDCInterface *cdc, struct CDCChannel *channel, struct CDCRequest *request );
S32 CDC_ReadBytes( struct CDCInterface *cdc, struct CDCChannel *channel, U8 *data, U32 length, S32 *reset, S32 wait, struct CDCRequest *cancel );
S32 CDC_WaitCAPIRead( struct CDCInterface *cdc, struct CDCChannel *channel, struct USB2_IORequest *io );
S32 CDC_ReadCAPI( struct CDCInterface *cdc, struct CDCChannel *channel, struct CDCRequest *request );
S32 CDC_ValidCAPIMessage( const U8 *data, U32 length );
S32 CDC_MDLMBulkEndpoints( const struct CDCInterface *cdc, U8 number, U8 alternate, struct CDCISDNEndpoints *endpoints );
S32 CDC_DataMembers( const struct CDCInterface *cdc, U8 *members );
S32 CDC_HasMember( const struct CDCInterface *cdc, U8 number );
S32 CDC_ISDNEndpoints( const struct CDCInterface *cdc, U8 number, U8 alternate, struct CDCISDNEndpoints *endpoints );
S32 CDC_ISOValid( const U8 *record, U32 count, const struct CDCISDNEndpoint *endpoint, S32 read );
void CDC_ISOPrepare( struct CDCISOTransfer *transfer, struct USB2_IORequest *io, U8 *record,
	U32 count, const struct CDCISDNEndpoint *endpoint, S32 read );
S32 CDC_ISOComplete( struct CDCISOTransfer *transfer, const struct CDCISDNEndpoint *endpoint, S32 error );
S32 CDC_ISOData( struct USB2_EPResource *resource, struct CDCRequest *request, const struct CDCISDNEndpoint *endpoint );
S32 CDC_ISODuplexValid( const struct CDCRequest *request, const struct CDCISDNEndpoints *endpoints );
S32 CDC_ISODuplex( struct CDCInterface *cdc, struct CDCChannel *channel, struct CDCRequest *request,
	const struct CDCISDNEndpoints *endpoints );
void CDC_ISOQueueInit( struct CDCISOQueue *queue, struct USB2_EPResource *resource,
	const struct CDCISDNEndpoint *endpoint, S32 read );
void CDC_ISOQueueSubmit( struct CDCISOQueue *queue, U8 *record, U32 count, S32 continuous );
S32 CDC_ISOQueueComplete( struct CDCISOQueue *queue );
void CDC_ISOQueueAbort( struct CDCISOQueue *queue );
void CDC_ISOQueueDrain( struct CDCISOQueue *queue );
S32 CDC_ISOStream( struct CDCInterface *cdc, struct CDCChannel *channel, struct CDCRequest *request,
	const struct CDCISDNEndpoints *endpoints );
void CDC_ISOStreamClient( struct CDCRequest *request );
S32 CDC_ISDNRequest( const struct CDCInterface *cdc, const struct CDCRequest *request );
S32 CDC_CAPIMember( const struct CDCInterface *cdc, U8 number, U8 alternate );
S32 CDC_CAPIConfig( const struct CDCInterface *cdc );
S32 CDC_OBEXMember( const struct CDCInterface *cdc, U8 number, U8 alternate );
void CDC_LoadConfig( struct CDCInterface *cdc );
const U8 *CDC_FindFunctional( const struct CDCInterface *cdc, U8 subtype, U8 minimum );
const U8 *CDC_FindInterfaceFunctional( const struct CDCInterface *cdc, U8 number, U8 subtype, U8 minimum );
void CDC_LoadTelephone( struct CDCInterface *cdc );
S32 CDC_TelephoneConfig( const struct CDCInterface *cdc );
S32 CDC_ManagementConfig( struct CDCInterface *cdc );
S32 CDC_TelephoneRequest( const struct CDCInterface *cdc, const struct CDCRequest *request );
S32 CDC_PSTNNoticeHeader( const struct CDCInterface *cdc, const U8 *data, U32 payload );
S32 CDC_PSTNNoticePayload( const U8 *data, U32 length );
S32 CDC_FramedNotice( struct CDCInterface *cdc, struct CDCRequest *request, U16 endpoint, S32 type, U32 limit );
S32 CDC_NoticeEndpoint( const struct CDCInterface *cdc, U16 *endpoint, S32 interrupt_only, S32 unique );
S32 CDC_ATMConfig( struct CDCInterface *cdc );
S32 CDC_ISOEndpointSize( const struct CDCInterface *cdc, const U8 *desc, U32 remaining, struct CDCISDNEndpoint *endpoint );
S32 CDC_ATMEndpoints( const struct CDCInterface *cdc, U8 number, U8 alternate, struct CDCISDNEndpoints *endpoints );
S32 CDC_ATMRequest( const struct CDCInterface *cdc, const struct CDCRequest *request );
S32 CDC_ATMPrepareFormat( struct CDCInterface *cdc, U8 format );
S32 CDC_ATMFinishFormat( struct CDCInterface *cdc, U8 format );
U32 CDC_ATMLimit( const struct CDCInterface *cdc );
S32 CDC_ATMFeed( struct CDCATMFramer *framer, const U8 *packet, U32 length, U32 capacity, U32 *offset );
S32 CDC_ATMValidFrame( U8 format, U32 limit, const U8 *data, U32 length );
S32 CDC_ATMValidData( const struct CDCInterface *cdc, const U8 *data, U32 length );
S32 CDC_SendATMISO( struct CDCInterface *cdc, struct CDCChannel *channel, struct CDCRequest *request,
	const struct CDCISDNEndpoint *endpoint );
S32 CDC_ReadATMISO( struct CDCInterface *cdc, struct CDCChannel *channel, struct CDCRequest *request,
	const struct CDCISDNEndpoint *endpoint );
S32 CDC_ReadATM( struct CDCInterface *cdc, struct CDCChannel *channel, struct CDCRequest *request );
S32 CDC_Notify( struct CDCInterface *cdc, struct CDCRequest *request );
S32 CDC_Execute( struct CDCInterface *cdc, struct CDCRequest *request );
const char *CDC_Title( U8 subclass );
const struct CDCControlRule *CDC_Rule( U8 subclass, const struct USB2_CDCCommand *command, U32 length );

#endif
