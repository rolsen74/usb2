
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "PCIEthernet.h"

// --

#define ETH_POLL_US		   2000U
#define ETH_DISPATCH_LIMIT 32U

struct WorkerStartup
{
	struct Message		Message;
	struct PCIEthBase * Base;
	BOOL				Ready;
};

// --

static BOOL
Publish ( struct PCIEthBase * base )
{
	struct IORequest	  request;
	struct USB2EthIFace * ethernet;
	struct USB2EthUnit *  unit;

	ULONG number;

	request						 = (struct IORequest){ 0 };
	request.io_Message.mn_Length = sizeof ( request );

	if ( IExec->OpenDevice ( USB2_ETH_DEVICE, USB2_ETH_BACKEND_UNIT, &request, 0 ) )
	{
		return ( FALSE );
	}

	unit = NULL;

	if ( request.io_Device->dd_Library.lib_Revision >= USB2ETH_CLASS_REVISION )
	{
		ethernet = (PTR)IExec->GetInterface ( (PTR)request.io_Device, "main", 1, NULL );

		if ( ethernet )
		{
			unit = ethernet->RegisterClassAdapter ( &PCIEth_Ops, base, &number, USB2ETH_ADAPTER_UNKNOWN, PCI_ETH_TITLE,
													PCI_ETH_DRIVER, NULL );

			IExec->DropInterface ( (PTR)ethernet );
		}
	}

	IExec->CloseDevice ( &request );

#ifndef USB2_QUIET
	if ( unit )
	{
		IExec->DebugPrintF ( "USB2 Ethernet: %s (%04lx:%04lx) registered on unit %lu\n", PCI_ETH_TITLE, (ULONG)PCI_ETH_VENDOR,
							 (ULONG)PCI_ETH_PRODUCT, number );
	}
#endif

	return ( unit != NULL );
}

// --

static void
CancelPending ( struct PCIEthBase * base, struct List * list )
{
	struct IOSana2Req * request;
	struct IOSana2Req * next;

	for ( request = (PTR)IExec->GetHead ( list ); request; request = next )
	{
		next = (PTR)IExec->GetSucc ( (PTR)request );

		if ( PCIEth_Cancelled ( base, request ) )
		{
			IExec->Remove ( (PTR)request );

			PCIEth_Reply ( base, request );
		}
	}
}

// --

static void
Run ( struct PCIEthBase * base, struct TimeRequest * timer )
{
	struct IOSana2Req * request;

	U32 count;
	U32 wake;

	wake = 1UL << base->Inbox->mp_SigBit;

	for ( ;; )
	{
		for ( count = 0; count < ETH_DISPATCH_LIMIT; count++ )
		{
			request = (PTR)IExec->GetMsg ( base->Inbox );

			if ( ! request )
			{
				break;
			}

			PCIEth_Dispatch ( base, request );
		}

		CancelPending ( base, &base->Reads );

		CancelPending ( base, &base->Writes );

		CancelPending ( base, &base->Events );

		if ( base->Online )
		{
			PCIEth_Poll ( base );
		}

		if ( ! base->Online )
		{
			if ( count < ETH_DISPATCH_LIMIT )
			{
				IExec->Wait ( wake );
			}

			continue;
		}

		timer->Request.io_Command = TR_ADDREQUEST;
		timer->Time.Seconds		  = 0;
		timer->Time.Microseconds  = ETH_POLL_US;

		if ( IExec->DoIO ( (PTR)timer ) )
		{
			base->Fault = TRUE;

			PCIEth_Signal ( base, S2EVENT_ERROR | S2EVENT_HARDWARE );

			PCIEth_Offline ( base );
		}
	}
}

// --

static S32
Worker ( void )
{
	struct WorkerStartup * startup;
	struct PCIEthBase *	   base;
	struct MsgPort *	   timer_port;
	struct TimeRequest *   timer;

	BOOL opened;

	startup = IExec->FindTask ( NULL )->tc_UserData;
	base	= startup->Base;
	timer	= NULL;
	opened	= FALSE;

	base->Worker = IExec->FindTask ( NULL );

	base->Inbox = IExec->AllocSysObjectTags ( ASOT_PORT, TAG_END );

	timer_port = IExec->AllocSysObjectTags ( ASOT_PORT, TAG_END );

	if ( ( base->Inbox ) && ( timer_port ) )
	{
		timer = IExec->AllocSysObjectTags ( ASOT_IOREQUEST, ASOIOR_Size, sizeof ( *timer ), ASOIOR_ReplyPort, timer_port,
											TAG_END );
	}

	if ( timer )
	{
		opened = ! IExec->OpenDevice ( TIMERNAME, UNIT_MICROHZ, (PTR)timer, 0 );
	}

	if ( opened )
	{
		base->Timer = (PTR)IExec->GetInterface ( (PTR)timer->Request.io_Device, "main", 1, NULL );
	}

	if ( base->Timer )
	{
		IExec->CopyMem ( base->FactoryAddress, base->Address, ETH_ADDR_BYTES );

		startup->Ready = Publish ( base );

		if ( startup->Ready )
		{
			IExec->ReplyMsg ( &startup->Message );

			Run ( base, timer );
		}

		IExec->DropInterface ( (PTR)base->Timer );
	}

	if ( opened )
	{
		IExec->CloseDevice ( (PTR)timer );
	}

	if ( timer )
	{
		IExec->FreeSysObject ( ASOT_IOREQUEST, timer );
	}

	if ( timer_port )
	{
		IExec->FreeSysObject ( ASOT_PORT, timer_port );
	}

	if ( base->Inbox )
	{
		IExec->FreeSysObject ( ASOT_PORT, base->Inbox );
	}

	// Keep the failed library mapped while the process returns to DOS.
	IExec->Forbid ();

	IExec->ReplyMsg ( &startup->Message );

	return ( RETURN_FAIL );
}

// --

SEC_CODE BOOL
PCIEth_StartWorker ( struct PCIEthBase * base, struct DOSIFace * dos )
{
	struct WorkerStartup * startup;
	struct MsgPort *	   reply;

	BOOL ready;

	reply = IExec->AllocSysObjectTags ( ASOT_PORT, TAG_END );

	if ( ! reply )
	{
		return ( FALSE );
	}

	startup = IExec->AllocSysObjectTags ( ASOT_MESSAGE, ASOMSG_Size, sizeof ( *startup ), ASOMSG_ReplyPort, reply, TAG_END );

	ready = FALSE;

	if ( startup )
	{
		startup->Base  = base;
		startup->Ready = FALSE;

		if ( dos->CreateNewProcTags (	 //
				 NP_Entry, Worker,		 //
				 NP_Name, PCI_ETH_TITLE, //
				 NP_UserData, startup,	 //
				 NP_Child, FALSE,		 //
				 NP_Input, 0,			 //
				 NP_Output, 0,			 //
				 NP_CurrentDir, 0,		 //
				 NP_ProgramDir, 0,		 //
				 NP_CopyVars, FALSE,	 //
				 TAG_END ) )
		{
			IExec->WaitPort ( reply );

			IExec->GetMsg ( reply );

			ready = startup->Ready;
		}

		IExec->FreeSysObject ( ASOT_MESSAGE, startup );
	}

	IExec->FreeSysObject ( ASOT_PORT, reply );

	return ( ready );
}

// --
