
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "PCIEthernet.h"
#include <devices/newstyle.h>

// --

static const UWORD Commands[] =
{
	NSCMD_DEVICEQUERY,
	CMD_READ,
	CMD_WRITE,
	CMD_FLUSH,
	S2_DEVICEQUERY,
	S2_GETSTATIONADDRESS,
	S2_CONFIGINTERFACE,
	S2_ADDMULTICASTADDRESS,
	S2_DELMULTICASTADDRESS,
	S2_ADDMULTICASTADDRESSES,
	S2_DELMULTICASTADDRESSES,
	S2_MULTICAST,
	S2_BROADCAST,
	S2_TRACKTYPE,
	S2_UNTRACKTYPE,
	S2_GETTYPESTATS,
	S2_GETSPECIALSTATS,
	S2_GETGLOBALSTATS,
	S2_ONEVENT,
	S2_READORPHAN,
	S2_ONLINE,
	S2_OFFLINE,
	S2_SANA2HOOK,
	0
};

// --

// Caller holds the submission lock.
static struct PCIEthSubmission *
Find( struct PCIEthBase *base, struct IOSana2Req *request )
{
	struct PCIEthSubmission *submission;

	for( submission = (PTR) IExec->GetHead( &base->Submissions ); submission;
		submission = (PTR) IExec->GetSucc( &submission->Node ) )
	{
		if ( submission->Request == request )
		{
			return ( submission );
		}
	}

	return ( NULL );
}

// --

SEC_CODE BOOL
PCIEth_Cancelled( struct PCIEthBase *base, struct IOSana2Req *request )
{
	struct PCIEthSubmission *submission;

	BOOL cancelled;

	IExec->ObtainSemaphore( &base->Lock );

	submission = Find( base, request );

	cancelled = ( ! submission ) || ( submission->Cancelled );

	IExec->ReleaseSemaphore( &base->Lock );

	return ( cancelled );
}

// --

SEC_CODE void
PCIEth_Reply( PTR context, struct IOSana2Req *request )
{
	struct PCIEthBase *base;
	struct PCIEthSubmission *submission;
	struct PCIEthOpener *opener;

	BOOL free_opener;

	base = context;

	IExec->ObtainSemaphore( &base->Lock );

	submission = Find( base, request );

	if ( ! submission )
	{
		IExec->ReleaseSemaphore( &base->Lock );

		return;
	}

	if ( submission->Cancelled )
	{
		request->ios2_Req.io_Error = IOERR_ABORTED;
		request->ios2_WireError = S2WERR_GENERIC_ERROR;
	}

	opener = submission->Opener;
	free_opener = ! --opener->Refs;

	IExec->Remove( &submission->Node );

	IExec->ReleaseSemaphore( &base->Lock );

	if ( free_opener )
	{
		IExec->FreeVec( opener );
	}

	IExec->FreeVec( submission );

	IExec->ReplyMsg( &request->ios2_Req.io_Message );
}

// --

static LONG
Open( PTR adapter, struct IOSana2Req *request, ULONG flags )
{
	struct PCIEthBase *base;
	struct PCIEthOpener *opener;
	const struct TagItem *tags;

	base = adapter;
	tags = request->ios2_BufferManagement;

	if ( flags & SANA2OPF_PROM )
	{
		return ( IOERR_OPENFAIL );
	}

	opener = IExec->AllocVecTags( sizeof( *opener ), AVT_Type, MEMF_SHARED, AVT_ClearWithValue, 0, TAG_END );

	if ( ! opener )
	{
		return ( IOERR_OPENFAIL );
	}

	if ( tags )
	{
		opener->CopyTo = (PTR) IUtility->GetTagData( S2_CopyToBuff, 0, tags );

		opener->CopyFrom = (PTR) IUtility->GetTagData( S2_CopyFromBuff, 0, tags );

		opener->Filter = (PTR) IUtility->GetTagData( S2_PacketFilter, 0, tags );
	}

	IExec->ObtainSemaphore( &base->Lock );

	if ( ( base->Exclusive ) || ( ( base->Opens ) && ( flags & SANA2OPF_MINE ) ) )
	{
		IExec->ReleaseSemaphore( &base->Lock );

		IExec->FreeVec( opener );

		return ( IOERR_OPENFAIL );
	}

	base->Opens++;
	base->Exclusive = ( flags & SANA2OPF_MINE ) != 0;
	opener->Refs = 1;
	request->ios2_BufferManagement = opener;

	IExec->ReleaseSemaphore( &base->Lock );

	return ( 0 );
}

// --

static void
Close( PTR adapter, struct IOSana2Req *request )
{
	struct PCIEthBase *base;
	struct PCIEthOpener *opener;
	struct PCIEthSubmission *submission;

	BOOL free_opener;

	base = adapter;
	opener = request->ios2_BufferManagement;

	IExec->ObtainSemaphore( &base->Lock );

	opener->Closing = TRUE;
	free_opener = ! --opener->Refs;
	base->Opens--;
	base->Exclusive = FALSE;
	request->ios2_BufferManagement = NULL;

	for( submission = (PTR) IExec->GetHead( &base->Submissions ); submission;
		submission = (PTR) IExec->GetSucc( &submission->Node ) )
	{
		if ( submission->Opener == opener )
		{
			submission->Cancelled = TRUE;
		}
	}

	IExec->ReleaseSemaphore( &base->Lock );

	IExec->Signal( base->Worker, 1UL << base->Inbox->mp_SigBit );

	if ( free_opener )
	{
		IExec->FreeVec( opener );
	}
}

// --

static void
Begin( PTR adapter, struct IOSana2Req *request )
{
	struct PCIEthBase *base;
	struct PCIEthSubmission *submission;
	struct PCIEthOpener *opener;

	base = adapter;

	submission = IExec->AllocVecTags( sizeof( *submission ), AVT_Type, MEMF_SHARED, AVT_ClearWithValue, 0, TAG_END );

	IExec->ObtainSemaphore( &base->Lock );

	if ( Find( base, request ) )
	{
		IExec->ReleaseSemaphore( &base->Lock );

		IExec->FreeVec( submission );

		return;
	}

	opener = request->ios2_BufferManagement;
	request->ios2_Req.io_Flags &= ~IOF_QUICK;
	request->ios2_Req.io_Message.mn_Node.ln_Type = NT_MESSAGE;

	if ( ( submission ) && ( opener ) && ( ! opener->Closing ) )
	{
		opener->Refs++;
		submission->Opener = opener;
		submission->Request = request;

		IExec->AddTail( &base->Submissions, &submission->Node );

		IExec->PutMsg( base->Inbox, &request->ios2_Req.io_Message );

		IExec->ReleaseSemaphore( &base->Lock );

		return;
	}

	IExec->ReleaseSemaphore( &base->Lock );

	IExec->FreeVec( submission );

	request->ios2_Req.io_Error = S2ERR_NO_RESOURCES;
	request->ios2_WireError = S2WERR_GENERIC_ERROR;

	IExec->ReplyMsg( &request->ios2_Req.io_Message );
}

// --

static void
Abort( PTR adapter, struct IOSana2Req *request )
{
	struct PCIEthBase *base;
	struct PCIEthSubmission *submission;

	base = adapter;

	IExec->ObtainSemaphore( &base->Lock );

	submission = Find( base, request );

	if ( submission )
	{
		submission->Cancelled = TRUE;

		IExec->Signal( base->Worker, 1UL << base->Inbox->mp_SigBit );
	}

	IExec->ReleaseSemaphore( &base->Lock );
}

// --

static void
Destroy( PTR adapter __attribute__((unused)) )
{
	// The PCI library and its registered unit are resident until reboot.
}

// --

const struct USB2EthOps PCIEth_Ops =
{
	.Commands = Commands,
	.Open = Open,
	.Close = Close,
	.Begin = Begin,
	.Abort = Abort,
	.Destroy = Destroy
};

// --
