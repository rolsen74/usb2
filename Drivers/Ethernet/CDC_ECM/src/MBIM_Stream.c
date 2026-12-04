
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "All.h"
#include "Commands.h"
#include "MBIM.h"

// --

#define MBIM_CID_DSS_CONNECT 1U
#define MBIM_STATUS_BUSY 1U
#define MBIM_STATUS_CONTEXT_NOT_ACTIVATED 16U
#define MBIM_STATUS_SERVICE_NOT_ACTIVATED 17U

struct MBIMStream
{
	struct Node Node;
	struct List Reads;
	U8 Kind;
	U8 Session;
	U8 IPType;
	U8 Active;
	U8 Uncertain;
	U8 Service[16];
	U16 MTU;
	U16 DSSRxLimit;
	U16 IPv4MTU;
	U16 IPv6MTU;
};

// --

static struct MBIMStream *
FindStream( struct devUnit *unit, U8 kind, U8 session )
{
	struct MBIMStream *stream;

	if ( ! unit->unit_MBIMStreams.lh_Head )
	{
		return ( NULL );
	}

	for( stream = (PTR) IExec->GetHead( &unit->unit_MBIMStreams ); stream;
		stream = (PTR) IExec->GetSucc( &stream->Node ) )
	{
		if ( ( stream->Kind == kind ) && ( stream->Session == session ) )
		{
			return ( stream );
		}
	}

	return ( NULL );
}

// --

static const U8 DSSService[16] =
{
	0xc0, 0x8a, 0x26, 0xdd, 0x77, 0x18, 0x43, 0x82, 0x84, 0x82, 0x6e, 0x0d, 0x58, 0x3c, 0x4d, 0x0e
};

// --

static S32
BeginControl( struct devUnit *unit, struct MBIMStream *stream, struct IOSana2Req *req, struct USB2MBIMStreamIO *io )
{
	struct MBIMRecovery *exchange;

	U8 request[MBIM_COMMAND_HEADER + MBIM_CONNECT_INFO_MAX];
	U8 info[MBIM_CONNECT_INFO_MAX];
	const U8 *service;
	U32 cid;
	U32 length;
	U16 bytes;
	S32 active;
	S32 set;

	active = io->Operation == USB2_MBIM_STREAM_OPEN;
	set = io->Operation != USB2_MBIM_STREAM_IP_CONFIG;
	service = NULL;

	if ( ! set )
	{
		cid = MBIM_CID_IP_CONFIGURATION;
		length = MBIM_IP_INFO_SIZE;

		memset( info, 0, length );

		CDC_Put32( info, stream->Session );
	}
	else if ( stream->Kind == USB2_MBIM_DSS )
	{
		cid = MBIM_CID_DSS_CONNECT;
		service = DSSService;
		length = 24;

		memcpy( info, stream->Service, sizeof( stream->Service ) );

		CDC_Put32( info + 16, stream->Session );

		CDC_Put32( info + 20, active );
	}
	else
	{
		cid = MBIM_CID_CONNECT;

		length = MBIM_FormatConnect( info, stream->Session, stream->IPType, active, io->APN );

		if ( ! length )
		{
			return ( S2ERR_BAD_ARGUMENT );
		}
	}

	bytes = MBIM_EncodeService( request, service, cid, set, info, length );

	CDC_StopNotify( unit );

	if ( set )
	{
		stream->Uncertain = TRUE;
	}

	exchange = &unit->unit_MBIMStreamExchange;

	memset( exchange, 0, sizeof( *exchange ) );

	exchange->Started = MBIM_Now();
	unit->unit_MBIMStreamControl = req;

	exchange->ID = MBIM_BeginExchange( unit, MBIM_COMMAND, request, bytes, exchange->Started, 1000000U );

	if ( ( stream->Kind == USB2_MBIM_IP ) && ( active ) )
	{
		MBIM_ClearSecret( request, bytes );

		MBIM_ClearSecret( info, length );
	}

	if ( ! exchange->ID )
	{
		unit->unit_MBIMStreamControl = NULL;

		return ( S2ERR_OUTOFSERVICE );
	}

	return ( 0 );
}

// --

static S32
ValidAPN( const char *name )
{
	U32 index;
	U8 c;

	for( index = 0; index < USB2_MBIM_APN_SIZE; index++ )
	{
		c = name[index];

		if ( ! c )
		{
			return ( index != 0 );
		}

		if ( ! ( ( ( c >= 'a' ) && ( c <= 'z' ) ) || ( ( c >= 'A' ) && ( c <= 'Z' ) ) ||
			( ( c >= '0' ) && ( c <= '9' ) ) || ( c == '.' ) || ( c == '-' ) ) )
		{
			break;
		}
	}

	return ( FALSE );
}

// --

static S32
OpenStream( struct devUnit *unit, struct MBIMStream *stream, struct IOSana2Req *req, struct USB2MBIMStreamIO *io )
{
	static const U8 nil[16];

	S32 error;

	if ( ( io->Kind == USB2_MBIM_IP ) && ( ( ! ValidAPN( io->APN ) ) ||
		( io->IPType < MBIM_IPV4 ) || ( io->IPType > MBIM_IPV4V6 ) ||
		( ( io->IPType & MBIM_IPV6 ) && ( unit->unit_MBIMMaxMTU < MBIM_IPV6_MIN_MTU ) ) ) )
	{
		return ( S2ERR_BAD_ARGUMENT );
	}

	if ( ( io->Kind == USB2_MBIM_DSS ) && ( ! memcmp( io->Service, nil, sizeof( nil ) ) ) )
	{
		return ( S2ERR_BAD_ARGUMENT );
	}

	if ( ( stream ) && ( ( stream->Active ) || ( stream->Uncertain ) ) )
	{
		return ( S2ERR_BAD_STATE );
	}

	if ( ! stream )
	{
		stream = IExec->AllocVecTags( sizeof( *stream ), AVT_Clear, 0, TAG_END );

		if ( ! stream )
		{
			return ( S2ERR_NO_RESOURCES );
		}

		IExec->NewList( &stream->Reads );

		IExec->AddTail( &unit->unit_MBIMStreams, &stream->Node );

		stream->Kind = io->Kind;
		stream->Session = io->Session;
	}

	stream->IPType = io->IPType;
	stream->MTU = stream->Kind == USB2_MBIM_DSS ? unit->unit_MBIMDSSTxLimit : 0;
	stream->DSSRxLimit = unit->unit_MBIMDSSRxLimit;
	stream->IPv4MTU = 0;
	stream->IPv6MTU = 0;

	memcpy( stream->Service, io->Service, sizeof( stream->Service ) );

	error = BeginControl( unit, stream, req, io );

	if ( ( error ) && ( ! stream->Uncertain ) )
	{
		IExec->Remove( &stream->Node );

		IExec->FreeVec( stream );
	}

	return ( error );
}

// --

static void
StopStreamIO( struct devUnit *unit, struct MBIMStream *stream )
{
	struct IONode *node;
	const struct IOSana2Req *req;
	const struct USB2MBIMStreamIO *io;

	AbortReqOnList( unit, &stream->Reads, NULL, S2WERR_UNIT_DISCONNECTED );

	for( node = (PTR) IExec->GetHead( &unit->unit_USBBulkOutActiveList ); node;
		node = (PTR) IExec->GetSucc( &node->Node ) )
	{
		req = node->TxFrames[0].Request;

		if ( ( node->TxCount == 1 ) && ( ! node->AbortError ) &&
			( req->ios2_Req.io_Command == USB2_ETH_CMD_MBIM_STREAM ) )
		{
			io = req->ios2_Data;

			if ( ( io->Kind == stream->Kind ) && ( io->Session == stream->Session ) )
			{
				node->AbortError = IOERR_ABORTED;
				node->AbortWire = S2WERR_UNIT_DISCONNECTED;

				IExec->AbortIO( (PTR) node->USBRequest );
			}
		}
	}
}

// --

static S32
CloseStream( struct devUnit *unit, struct MBIMStream *stream, struct IOSana2Req *req, struct USB2MBIMStreamIO *io )
{
	if ( ! stream )
	{
		return ( 0 );
	}

	if ( stream->Active )
	{
		stream->Active = FALSE;
		stream->Uncertain = TRUE;
	}

	StopStreamIO( unit, stream );

	if ( stream->Uncertain )
	{
		return ( BeginControl( unit, stream, req, io ) );
	}

	IExec->Remove( &stream->Node );

	IExec->FreeVec( stream );

	return ( 0 );
}

// --

void
MBIM_StreamDeactivated( struct devUnit *unit, U8 session )
{
	struct MBIMStream *stream;
	const struct USB2MBIMStreamIO *pending;

	stream = FindStream( unit, USB2_MBIM_IP, session );

	if ( stream )
	{
		stream->Active = FALSE;
		pending = unit->unit_MBIMStreamControl ? unit->unit_MBIMStreamControl->ios2_Data : NULL;

		if ( ( ! pending ) || ( pending->Operation != USB2_MBIM_STREAM_OPEN ) ||
			( pending->Kind != USB2_MBIM_IP ) || ( pending->Session != session ) )
		{
			stream->Uncertain = FALSE;
		}

		StopStreamIO( unit, stream );
	}
}

// --

static S32
ValidateAddresses( const U8 *reply, U32 length, U32 flags,
	U32 address_field, U32 gateway_field, U32 dns_field, U32 width )
{
	U32 offset;
	U32 count;
	U32 index;
	U32 entry;

	entry = width + 4;

	if ( flags & 1 )
	{
		count = CDC_Get32( reply + address_field );
		offset = CDC_Get32( reply + address_field + 4 );

		if ( ( count ) && ( ( count > length / entry ) || ( ! MBIM_ConfigRange( offset, count * entry, length ) ) ) )
		{
			return ( FALSE );
		}

		for( index = 0; index < count; index++ )
		{
			if ( CDC_Get32( reply + offset + index * entry ) > width * 8 )
			{
				return ( FALSE );
			}
		}
	}

	if ( ( flags & 2 ) && ( ! MBIM_ConfigRange( CDC_Get32( reply + gateway_field ), width, length ) ) )
	{
		return ( FALSE );
	}

	if ( flags & 4 )
	{
		count = CDC_Get32( reply + dns_field );
		offset = CDC_Get32( reply + dns_field + 4 );

		if ( ( count ) && ( ( count > length / width ) || ( ! MBIM_ConfigRange( offset, count * width, length ) ) ) )
		{
			return ( FALSE );
		}
	}

	return ( TRUE );
}

// --

static S32
UpdateStreamConfig( struct devUnit *unit, struct MBIMStream *stream, const U8 *reply, U32 length )
{
	U32 flags;
	U32 ipv4;
	U32 ipv6;

	if ( ( length < MBIM_IP_INFO_SIZE ) || ( CDC_Get32( reply ) != stream->Session ) || ( ! stream->Active ) )
	{
		return ( FALSE );
	}

	ipv4 = stream->IPv4MTU;
	ipv6 = stream->IPv6MTU;
	flags = CDC_Get32( reply + 4 );

	if ( ( ! ValidateAddresses( reply, length, flags, 12, 28, 36, 4 ) ) ||
		( ( flags & 8 ) && ( CDC_Get32( reply + 52 ) < 68 ) ) )
	{
		return ( FALSE );
	}

	if ( ( flags & 8 ) && ( stream->IPType & MBIM_IPV4 ) )
	{
		ipv4 = MIN( unit->unit_MBIMMaxMTU, CDC_Get32( reply + 52 ) );
	}

	flags = CDC_Get32( reply + 8 );

	if ( ( ! ValidateAddresses( reply, length, flags, 20, 32, 44, 16 ) ) ||
		( ( flags & 8 ) && ( CDC_Get32( reply + 56 ) < MBIM_IPV6_MIN_MTU ) ) )
	{
		return ( FALSE );
	}

	if ( ( flags & 8 ) && ( stream->IPType & MBIM_IPV6 ) )
	{
		ipv6 = MIN( unit->unit_MBIMMaxMTU, CDC_Get32( reply + 56 ) );
	}

	stream->IPv4MTU = ipv4;
	stream->IPv6MTU = ipv6;
	stream->MTU = ( ipv4 && ipv6 ) ? MIN( ipv4, ipv6 ) : MAX( ipv4, ipv6 );

	return ( TRUE );
}

// --

void
MBIM_StreamIPChanged( struct devUnit *unit, U8 session, const U8 *reply, U32 length )
{
	struct MBIMStream *stream;

	stream = FindStream( unit, USB2_MBIM_IP, session );

	if ( ( stream ) && ( UpdateStreamConfig( unit, stream, reply, length ) ) )
	{
		SignalSanaEvent( unit, S2EVENT_CONFIGCHANGED );
	}
}

// --

static S32
ApplyStreamConfig( struct devUnit *unit, struct MBIMStream *stream, struct USB2MBIMStreamIO *io, U32 length )
{
	const U8 *reply;

	reply = unit->unit_MBIMReply + MBIM_COMMAND_HEADER;

	if ( ! UpdateStreamConfig( unit, stream, reply, length ) )
	{
		return ( S2ERR_OUTOFSERVICE );
	}

	io->MTU = stream->MTU;
	io->Actual = length;

	if ( length > io->Length )
	{
		return ( S2ERR_MTU_EXCEEDED );
	}

	memcpy( io->Buffer, reply, length );

	return ( 0 );
}

// --

static S32
ValidDatagram( const struct MBIMStream *stream, const U8 *data, U32 length, S32 read )
{
	if ( ! length )
	{
		return ( FALSE );
	}

	if ( stream->Kind == USB2_MBIM_DSS )
	{
		return ( length <= ( read ? stream->DSSRxLimit : stream->MTU ) );
	}

	if ( MBIM_IPLength( data, length ) != length )
	{
		return ( FALSE );
	}

	return ( ( data[0] >> 4 ) == 6 ? length <= stream->IPv6MTU : length <= stream->IPv4MTU );
}

// --

static S32
WriteStream( struct devUnit *unit, struct MBIMStream *stream, struct IOSana2Req *request,
	struct USB2MBIMStreamIO *io )
{
	struct IONode *node;

	U8 signature[4];
	U32 length;

	if ( ( ! io->Buffer ) || ( ! ValidDatagram( stream, io->Buffer, io->Length, FALSE ) ) )
	{
		return ( S2ERR_BAD_ARGUMENT );
	}

	if ( ( ! unit->unit_LinkUp ) || ( unit->unit_TxHalted ) )
	{
		return ( S2ERR_OUTOFSERVICE );
	}

	node = (PTR) IExec->RemHead( &unit->unit_USBBulkOutFreeList );

	if ( ! node )
	{
		return ( S2ERR_NO_RESOURCES );
	}

	if ( stream->Kind == USB2_MBIM_DSS )
	{
		memcpy( signature, unit->unit_NCMFormat32 ? "dss" : "DSS", 3 );
	}
	else
	{
		memcpy( signature, unit->unit_NCMFormat32 ? "ips" : "IPS", 3 );
	}

	signature[3] = stream->Session;

	memcpy( node->Buffer + unit->unit_NCMFrame, io->Buffer, io->Length );

	length = NCM_FrameDatagram( unit, node->Buffer, unit->unit_NCMFrame, io->Length, signature );

	node->TxCount = 1;
	node->TxFrames[0].Request = request;
	node->TxFrames[0].Length = io->Length;

	IExec->AddTail( &unit->unit_USBBulkOutActiveList, &node->Node );

	SubmitTX( unit, node, length );

	return ( 0 );
}

// --

void
MBIM_StreamCommand( struct devUnit *unit, struct IOSana2Req *request )
{
	struct USB2MBIMStreamIO *io;
	struct MBIMStream *stream;

	S32 error;

	io = request->ios2_Data;
	error = S2ERR_BAD_ARGUMENT;

	if ( ( ! io ) || ( request->ios2_DataLength != sizeof( *io ) ) ||
		( io->Version != USB2_MBIM_STREAM_VERSION ) || ( io->Session > 255 ) ||
		( ( io->Kind != USB2_MBIM_IP ) && ( io->Kind != USB2_MBIM_DSS ) ) ||
		( ( io->Kind == USB2_MBIM_IP ) && ( ! io->Session ) ) )
	{
		goto done;
	}

	io->Actual = 0;
	io->Status = USB2_MBIM_STATUS_UNAVAILABLE;

	if ( ( ! unit->unit_MBIMOpened ) || ( ! unit->unit_Running ) )
	{
		error = S2ERR_OUTOFSERVICE;

		goto done;
	}

	stream = FindStream( unit, io->Kind, io->Session );

	if ( io->Operation == USB2_MBIM_STREAM_CLOSE )
	{
		if ( ( unit->unit_MBIMRecovery.Step ) || ( unit->unit_MBIMStreamControl ) )
		{
			error = S2ERR_BAD_STATE;
		}
		else
		{
			error = CloseStream( unit, stream, request, io );
		}

		goto done;
	}

	if ( ( ! unit->unit_Online ) || ( ! unit->unit_ECMLink ) || ( ! unit->unit_LinkUp ) )
	{
		error = S2ERR_OUTOFSERVICE;

		goto done;
	}

	if ( io->Operation == USB2_MBIM_STREAM_OPEN )
	{
		error = ( unit->unit_MBIMStreamControl ) ? S2ERR_BAD_STATE : OpenStream( unit, stream, request, io );

		goto done;
	}

	if ( ( ! stream ) || ( ! stream->Active ) )
	{
		error = S2ERR_BAD_STATE;

		goto done;
	}

	io->MTU = stream->MTU;

	if ( ( ! stream->MTU ) &&
		( ( io->Operation == USB2_MBIM_STREAM_READ ) || ( io->Operation == USB2_MBIM_STREAM_WRITE ) ) )
	{
		error = S2ERR_BAD_STATE;

		goto done;
	}

	switch( io->Operation )
	{
		case USB2_MBIM_STREAM_IP_CONFIG:
		{
			if ( ( stream->Kind == USB2_MBIM_IP ) && ( io->Buffer ) )
			{
				error = ( unit->unit_MBIMStreamControl ) ? S2ERR_BAD_STATE : BeginControl( unit, stream, request, io );
			}
			break;
		}

		case USB2_MBIM_STREAM_READ:
		{
			if ( ( io->Buffer ) && ( io->Length ) )
			{
				IExec->AddTail( &stream->Reads, &request->ios2_Req.io_Message.mn_Node );

				return;
			}

			break;
		}

		case USB2_MBIM_STREAM_WRITE:
		{
			error = WriteStream( unit, stream, request, io );

			if ( ! error )
			{
				return;
			}

			break;
		}

		default:
		{
			error = IOERR_NOCMD;
			break;
		}
	}

done:
	if ( unit->unit_MBIMStreamControl == request )
	{
		return;
	}

	request->ios2_Req.io_Error = error;
	request->ios2_WireError = error ? S2WERR_GENERIC_ERROR : 0;

	ReplySanaRequest( unit, request );
}

// --

void
MBIM_StreamReceive( struct devUnit *unit, U8 kind, U8 session, const U8 *data, U32 length )
{
	struct MBIMStream *stream;
	struct USB2MBIMStreamIO *io;
	struct IOSana2Req *request;

	stream = FindStream( unit, kind, session );

	if ( ( ! stream ) || ( ! stream->Active ) || ( ! ValidDatagram( stream, data, length, TRUE ) ) )
	{
		return;
	}

	request = (PTR) IExec->RemHead( &stream->Reads );

	if ( request )
	{
		io = request->ios2_Data;
		io->Actual = length;
		io->MTU = stream->MTU;

		if ( length > io->Length )
		{
			request->ios2_Req.io_Error = S2ERR_MTU_EXCEEDED;
			request->ios2_WireError = S2WERR_BUFF_ERROR;
		}
		else
		{
			memcpy( io->Buffer, data, length );

			request->ios2_Req.io_Error = 0;
			request->ios2_WireError = 0;
		}

		ReplySanaRequest( unit, request );
	}
}

// --

S32
MBIM_AbortStreamRead( struct devUnit *unit, struct IOSana2Req *request )
{
	struct MBIMStream *stream;
	struct USB2MBIMStreamIO *io;

	if ( ( request->ios2_Req.io_Command != USB2_ETH_CMD_MBIM_STREAM ) ||
		( request->ios2_DataLength != sizeof( *io ) ) || ( ! request->ios2_Data ) )
	{
		return ( FALSE );
	}

	if ( unit->unit_MBIMStreamControl == request )
	{
		MBIM_CancelStreamControl( unit, S2WERR_GENERIC_ERROR );

		return ( TRUE );
	}

	io = request->ios2_Data;

	if ( io->Operation != USB2_MBIM_STREAM_READ )
	{
		return ( FALSE );
	}

	stream = FindStream( unit, io->Kind, io->Session );

	return ( ( stream ) && ( AbortReqOnList( unit, &stream->Reads, request, 0 ) ) );
}

// --

void
MBIM_FlushStreamReads( struct devUnit *unit, struct BufferManagement *owner, U32 wire )
{
	struct MBIMStream *stream;

	if ( ! unit->unit_MBIMStreams.lh_Head )
	{
		return;
	}

	if ( ( unit->unit_MBIMStreamControl ) &&
		( ( ! owner ) || ( unit->unit_MBIMStreamControl->ios2_BufferManagement == (PTR) owner ) ) )
	{
		MBIM_CancelStreamControl( unit, wire );
	}

	for( stream = (PTR) IExec->GetHead( &unit->unit_MBIMStreams ); stream;
		stream = (PTR) IExec->GetSucc( &stream->Node ) )
	{
		AbortReqOnListBackPtr( unit, &stream->Reads, owner, wire );
	}
}

// --

void
MBIM_FreeStreams( struct devUnit *unit )
{
	struct MBIMStream *stream;

	if ( ! unit->unit_MBIMStreams.lh_Head )
	{
		return;
	}

	MBIM_FlushStreamReads( unit, NULL, S2WERR_UNIT_DISCONNECTED );

	while( ( stream = (PTR) IExec->RemHead( &unit->unit_MBIMStreams ) ) )
	{
		IExec->FreeVec( stream );
	}
}

// --

static U32
StreamRemaining( struct devUnit *unit )
{
	struct MBIMRecovery *exchange;
	const struct USB2MBIMStreamIO *io;

	U32 limit;
	U32 remaining;

	exchange = &unit->unit_MBIMStreamExchange;
	io = unit->unit_MBIMStreamControl->ios2_Data;
	limit = ( ( io->Operation == USB2_MBIM_STREAM_OPEN ) && ( io->Kind == USB2_MBIM_IP ) ) ?
		MBIM_NETWORK_TIMEOUT : MBIM_TIMEOUT;

	remaining = MBIM_Remaining( exchange->Started, limit );

	if ( exchange->Assembly.Next )
	{
		remaining = MIN( remaining, MBIM_Remaining( exchange->LastFragment, MBIM_FRAGMENT_TIMEOUT ) );
	}

	return ( remaining );
}

// --

void
MBIM_StreamResponse( struct devUnit *unit, const U8 *fragment, U32 length )
{
	if ( unit->unit_MBIMStreamControl )
	{
		MBIM_CollectReply( unit, &unit->unit_MBIMStreamExchange, fragment, length, StreamRemaining( unit ) );
	}
}

// --

U32
MBIM_StreamReadBudget( struct devUnit *unit, U32 limit )
{
	U32 remaining;

	if ( ( unit->unit_MBIMStreamControl ) && ( ! unit->unit_MBIMStreamExchange.ReplyLength ) )
	{
		remaining = StreamRemaining( unit );

		if ( remaining )
		{
			limit = MIN( limit, remaining );
		}
	}

	return ( limit );
}

// --

void
MBIM_CancelStreamControl( struct devUnit *unit, U32 wire )
{
	struct IOSana2Req *req;
	struct MBIMRecovery *exchange;

	req = unit->unit_MBIMStreamControl;

	if ( ! req )
	{
		return;
	}

	unit->unit_MBIMStreamControl = NULL;
	exchange = &unit->unit_MBIMStreamExchange;

	if ( ( exchange->ID ) && ( ! exchange->ReplyLength ) )
	{
		MBIM_SendHostError( unit, exchange->ID, exchange->Error ? exchange->Error : MBIM_ERROR_CANCEL );
	}

	req->ios2_Req.io_Error = IOERR_ABORTED;
	req->ios2_WireError = wire;

	ReplySanaRequest( unit, req );
}

// --

static S32
FinishControl( struct devUnit *unit, struct MBIMStream *stream, struct USB2MBIMStreamIO *io, U32 reply_length )
{
	const U8 *service;
	const U8 *reply;

	U32 length;
	U32 cid;
	S32 active;
	S32 ok;

	active = io->Operation == USB2_MBIM_STREAM_OPEN;
	service = NULL;

	if ( io->Operation == USB2_MBIM_STREAM_IP_CONFIG )
	{
		cid = MBIM_CID_IP_CONFIGURATION;
	}
	else if ( stream->Kind == USB2_MBIM_DSS )
	{
		cid = MBIM_CID_DSS_CONNECT;
		service = DSSService;
	}
	else
	{
		cid = MBIM_CID_CONNECT;
	}

	if ( ! MBIM_ServiceResult( unit, service, cid, reply_length, &io->Status, &length ) )
	{
		return ( S2ERR_OUTOFSERVICE );
	}

	if ( cid == MBIM_CID_IP_CONFIGURATION )
	{
		return ( ! io->Status ? ApplyStreamConfig( unit, stream, io, length ) : S2ERR_OUTOFSERVICE );
	}

	reply = unit->unit_MBIMReply + MBIM_COMMAND_HEADER;

	if ( cid == MBIM_CID_DSS_CONNECT )
	{
		ok = ( ( ! io->Status ) && ( ! length ) ) || ( ( ! active ) && ( io->Status == MBIM_STATUS_SERVICE_NOT_ACTIVATED ) );
	}
	else
	{
		ok = ( ( ! active ) && ( io->Status == MBIM_STATUS_CONTEXT_NOT_ACTIVATED ) ) ||
			( ( ! io->Status ) && ( length >= 36 ) && ( CDC_Get32( reply ) == stream->Session ) &&
			( CDC_Get32( reply + 4 ) == ( active ? MBIM_ACTIVATED : MBIM_DEACTIVATED ) ) );
	}

	if ( ( active ) && ( ok ) )
	{
		io->MTU = stream->MTU;
	}
	else if ( ( ( ! active ) && ( ( ok ) || ( ! stream->Uncertain ) ) ) ||
		( ( active ) && ( io->Status ) && ( io->Status != MBIM_STATUS_BUSY ) ) )
	{
		IExec->Remove( &stream->Node );

		IExec->FreeVec( stream );
	}

	return ( ok ? 0 : S2ERR_OUTOFSERVICE );
}

// --

void
MBIM_StreamPoll( struct devUnit *unit )
{
	struct MBIMRecovery *exchange;
	struct MBIMStream *stream;
	struct USB2MBIMStreamIO *io;
	struct IOSana2Req *req;

	S32 error;

	req = unit->unit_MBIMStreamControl;

	if ( ! req )
	{
		return;
	}

	exchange = &unit->unit_MBIMStreamExchange;

	if ( exchange->ReplyLength )
	{
		io = req->ios2_Data;

		stream = FindStream( unit, io->Kind, io->Session );

		error = stream ? FinishControl( unit, stream, io, exchange->ReplyLength ) : S2ERR_BAD_STATE;
	}
	else
	{
		if ( ( ! exchange->Error ) && ( StreamRemaining( unit ) ) )
		{
			return;
		}

		if ( exchange->ID )
		{
			if ( ! exchange->Error )
			{
				exchange->Error = exchange->Assembly.Next ? MBIM_ERROR_TIMEOUT_FRAGMENT : MBIM_ERROR_CANCEL;
			}

			MBIM_SendHostError( unit, exchange->ID, exchange->Error );
		}

		error = S2ERR_OUTOFSERVICE;
	}

	req->ios2_Req.io_Error = error;
	req->ios2_WireError = error ? S2WERR_GENERIC_ERROR : 0;

	ReplySanaRequest( unit, req );

	unit->unit_MBIMStreamControl = NULL;
}

// --

void
MBIM_StreamComplete( struct devUnit *unit, struct IOSana2Req *req )
{
	struct USB2MBIMStreamIO *io;
	struct MBIMStream *stream;

	if ( ( req->ios2_Req.io_Command != USB2_ETH_CMD_MBIM_STREAM ) ||
		( req->ios2_DataLength != sizeof( *io ) ) || ( ! req->ios2_Data ) )
	{
		return;
	}

	io = req->ios2_Data;

	if ( ( ! req->ios2_Req.io_Error ) && ( io->Operation == USB2_MBIM_STREAM_WRITE ) )
	{
		io->Actual = io->Length;
	}
	else if ( ( req == unit->unit_MBIMStreamControl ) && ( ! req->ios2_Req.io_Error ) &&
		( io->Operation == USB2_MBIM_STREAM_OPEN ) )
	{
		stream = FindStream( unit, io->Kind, io->Session );

		if ( stream )
		{
			stream->Active = TRUE;
			stream->Uncertain = FALSE;
		}
	}
}

// --
