
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "usb2_all.h"

// --

struct WorkerState
{
	void ( *Free ) ( struct USBBase * usbbase, struct USB2_DriverNode * dn, PTR in );
	struct USB2_TaskNode * Node;
	struct USB2_HCDNode *  HCD;
	struct USB2_ASync *	   ASync;
	struct USBBase *	   Base;
	struct Task *		   Replacement;
	PTR					   UserData;
	PTR					   Intern;
	STR					   OriginalName;
	U32					   StackSize;
	U32					   ResumeMask;
	S32					   PromotionAttempted;
#ifdef DO_DEBUG
	U32 OriginalSignals;
#endif
};

// --

SEC_CODE static void
CmdStart_Finish ( struct WorkerState * worker )
{
	struct USB2_TaskNode * tn;
	struct USB2_HCDNode *  hn;
	struct ExecIFace *	   IExec;
	struct USBBase *	   usbbase;
	struct Task *		   self;

	tn		= worker->Node;
	hn		= worker->HCD;
	usbbase = worker->Base;
	IExec	= usbbase->usb_IExec;

	self = TASK_FIND ();

	IExec->Disable ();

	tn->tn_State   = TASK_State_Stopping;
	tn->tn_TaskAdr = NULL;

	IExec->Enable ();

	if ( worker->Free )
	{
		worker->Free ( usbbase, worker->UserData, worker->Intern );
	}

#ifdef DO_DEBUG
	if ( worker->OriginalSignals != TASK_SETSIGNAL ( 0, 0 ) )
	{
		IExec->DebugPrintF ( "USB : changed pending signals at exit for '%s'\n", self->tc_Node.ln_Name );
	}
#endif

	if ( worker->Intern )
	{
		MEM_FREEVEC ( worker->Intern );
	}

	self->tc_Node.ln_Name = worker->OriginalName;
	self->tc_UserData	  = NULL;

	if ( hn )
	{
		SEMAPHORE_OBTAIN ( &usbbase->usb_LockSemaphore );

		hn->hn_Task	 = NULL;
		tn->tn_Owner = NULL;

		TASK_UNLOCK ( tn );

		SEMAPHORE_RELEASE ( &usbbase->usb_LockSemaphore );
	}

	IExec->Disable ();

	ASYNC_SUB ( worker->ASync );

	tn->tn_State = TASK_State_Stopped;

	TASK_SIGNAL ( tn->tn_Parent, tn->tn_Mask );

	TASK_SIGNAL ( usbbase->usb_Master_Task.tn_TaskAdr, SIGBREAKF_CTRL_D );

	USBDEBUG ( "CmdStart_Entry           :  2 : Leave" );
}

// --

#include "Worker_Promote.c"

// --

SEC_CODE static void
CmdStart_Entry ( struct USB2_TaskMsg * tm )
{
	S32 ( *init ) ( struct USBBase * usbbase, struct USB2_DriverNode * dn, PTR in );
	void ( *main ) ( struct USBBase * usbbase, struct USB2_DriverNode * dn, PTR in );
	void ( *free ) ( struct USBBase * usbbase, struct USB2_DriverNode * dn, PTR in );
	struct WorkerState	   worker;
	struct USB2_TaskNode * tn;
	struct USB2_HCDNode *  user_hn;
	struct USB2_ASync *	   as;
	struct ExecIFace *	   IExec;
	struct USBBase *	   usbbase;
	struct Task *		   self;
	PTR					   user_data;
	STR					   task_name;
	STR					   org_name;
	U32					   name_len;
	U32					   stat;
	S32					   wait;
	S32					   process;
	PTR					   in;

	struct Task * parent;
	U32			  parent_mask;

	// Get Pointers, before msg is freed
	usbbase = tm->tm_Cmd.cm_usbbase;
	IExec	= usbbase->usb_IExec;
	USBDEBUG ( "CmdStart_Entry           :  1 : Enter" );

	// Reset return Status
	tm->tm_Cmd.cm_Result = TASK_Return_Stack_Error;
	main				 = tm->tm_Func_Entry;
	init				 = tm->tm_Func_Init;
	free				 = tm->tm_Func_Free;
	wait				 = tm->tm_Wait_For_Term;
	as					 = tm->tm_ASync;
	tn					 = tm->tm_Task;
	task_name			 = tm->tm_Name;
	user_data			 = tm->tm_UserData;
	user_hn				 = NULL;
	in					 = NULL;

	// --

	ASYNC_ADD ( as );

	// --
	// Set task name

	self	 = TASK_FIND ();
	org_name = self->tc_Node.ln_Name;
	process	 = self->tc_Node.ln_Type == NT_PROCESS;
	if ( task_name )
	{
		name_len = sizeof ( "USB ' " ) - 1;

		MEM_COPY ( "USB ' ", tn->tn_Name, name_len );

		while ( ( name_len < sizeof ( tn->tn_Name ) - sizeof ( " ' driver" ) ) && ( *task_name ) )
		{
			tn->tn_Name[name_len++] = *task_name++;
		}

		MEM_COPY ( " ' driver", &tn->tn_Name[name_len], sizeof ( " ' driver" ) );

		self->tc_Node.ln_Name = tn->tn_Name;
	}

	// --

	while ( user_data )
	{
		if ( tn->tn_Type != TASK_Type_HCD )
		{
			break;
		}

#ifdef DO_DEBUG

		if ( tn->tn_Owner )
		{
			USBPANIC ( "CmdStart_Entry           :: Already set tn_Owner  %p", tn->tn_Owner );
		}

#endif

		struct USB2_HCDNode * hn = user_data;

#ifdef DO_DEBUG

		if ( hn->hn_Task )
		{
			USBPANIC ( "CmdStart_Entry           :: Already set hn_Task  %p", hn->hn_Task );
		}

#endif

		if ( HCD_VALID ( hn ) != VSTAT_Okay )
		{
			break;
		}

		SEMAPHORE_OBTAIN ( &usbbase->usb_LockSemaphore );

		if ( TASK_LOCK ( tn ) == LSTAT_Okay )
		{
			tn->tn_Owner = hn;
			hn->hn_Task	 = tn;

			// Lock installed
			user_hn = hn;
		}

		SEMAPHORE_RELEASE ( &usbbase->usb_LockSemaphore );

		break;
	}

	// --

	tn->tn_TaskAdr = NULL;
	tn->tn_State   = TASK_State_Starting;
	tn->tn_Parent  = tm->tm_Cmd.cm_Task;
	tn->tn_Mask	   = tm->tm_Cmd.cm_Mask;

	worker.Free				  = free;
	worker.Node				  = tn;
	worker.HCD				  = user_hn;
	worker.ASync			  = as;
	worker.Base				  = usbbase;
	worker.Replacement		  = NULL;
	worker.UserData			  = user_data;
	worker.Intern			  = in;
	worker.OriginalName		  = org_name;
	worker.StackSize		  = tm->tm_StackSize;
	worker.ResumeMask		  = 0;
	worker.PromotionAttempted = FALSE;
#ifdef DO_DEBUG
	worker.OriginalSignals = TASK_SETSIGNAL ( 0, 0 );
#endif

	// Alloc Intern Struct
	if ( tm->tm_InternSize )
	{
		in = MEM_ALLOCVEC ( tm->tm_InternSize, TRUE );

		if ( ! in )
		{
			USBDEBUG ( "CmdStart_Entry           :: 3 : Error Allocating Memory (%ld)", tm->tm_InternSize );
			worker.Free = NULL;
			goto bailout;
		}
	}

	// --

	worker.Intern = in;

	if ( ! process )
	{
		self->tc_UserData = &worker;
	}

	// -- Call Init func if Any
	if ( init )
	{
		stat = init ( usbbase, user_data, in );
	}
	else
	{
		stat = TRUE;
	}

	if ( ! myIS_TASKRETURN_ERR ( stat ) )
	{
		tm->tm_Cmd.cm_Result = TASK_Return_Stack_Okay;
		tm					 = NULL; // Can't use tm any more
		// --
		IExec->Disable ();

		tn->tn_State   = TASK_State_Running;
		tn->tn_TaskAdr = self;

		IExec->Enable ();

		if ( ! wait )
		{
			parent		  = tn->tn_Parent;
			parent_mask	  = tn->tn_Mask;
			tn->tn_Parent = NULL;
			tn->tn_Mask	  = 0;

			TASK_SIGNAL ( parent, parent_mask );
		}

		if ( ( ! process ) && ( usbbase->usb_WorkerPromotionReady ) )
		{
			IExec->Signal ( self, SIGBREAKF_CTRL_E );
		}

		if ( main )
		{
			main ( usbbase, user_data, in );
		}
		else
		{
			// if root hub, we really need to send CTRL+E
			// but only if main is not set
		}
	}
	else
	{
		tm->tm_Cmd.cm_Result = myGET_TASKRETURN_CODE ( stat );
		tm					 = NULL; // Can't use tm any more
	}

	if ( worker.Replacement )
	{
		// The replacement now owns the worker state and will run its cleanup.
		self->tc_Node.ln_Name = org_name;
		self->tc_UserData	  = NULL;

		IExec->Signal ( worker.Replacement, worker.ResumeMask );

		return;
	}

bailout:
	CmdStart_Finish ( &worker );
}

// --

SEC_CODE static void
CmdStart_Process ( void )
{
	struct USB2_TaskMsg * tm;
	struct ExecIFace *	  IExec;
	struct Task *		  self;

	IExec = USB2_GetExecIFace ();

	self = IExec->FindTask ( NULL );

	tm				  = (PTR)self->tc_UserData;
	self->tc_UserData = NULL;

	CmdStart_Entry ( tm );
}

// --

SEC_CODE static S32
__Cmd_Start_Process ( struct USBBase * usbbase, struct intern * in UNUSED, struct USB2_TaskMsg * tm )
{
	struct USB2_TaskNode * tn;
	struct ExecIFace *	   IExec;
	struct DOSIFace *	   IDOS;
	struct Task *		   task;
	S32					   reply;

	USBDEBUG ( "__Cmd_Start_Process : 11 : TM    %p", tm );

	IExec = usbbase->usb_IExec;
	IDOS  = usbbase->usb_IDOS;
	reply = TRUE;
	task  = NULL;

	tn = TASK_ALLOC ( tm->tm_ASync );

	if ( ! tn )
	{
		USBERROR ( "__Cmd_Start_Process : Error allocating memory" );
		goto bailout;
	}

	// --
	tn->tn_Type = tm->tm_Type;

	// --
	// Small input validator
	tm->tm_StackSize = MAX ( tm->tm_StackSize, 1024 * 32 );
	tm->tm_Prioity	 = MAX ( tm->tm_Prioity, -100 );
	tm->tm_Prioity	 = MIN ( tm->tm_Prioity, +100 );
	// --
	if ( TASK_LOCK ( tn ) != LSTAT_Okay )
	{
		USBDEBUG ( "__Cmd_Start_Process : Error locking TN %p", tn );

		TASK_FREE ( tn );

		goto bailout;
	}
	tm->tm_Task = tn;
	// --

	if ( ( IDOS ) && ( IExec->FindTask ( NULL )->tc_Node.ln_Type == NT_PROCESS ) )
	{
		USBDEBUG ( "__Cmd_Start_Process : 12 : Process" );

		task = (PTR)IDOS->CreateNewProcTags (	  //
			NP_Name, "USB2 - Process Initialing", //
			NP_Child, TRUE,						  //
			NP_Priority, tm->tm_Prioity,		  //
			NP_StackSize, tm->tm_StackSize,		  //
			NP_Entry, CmdStart_Process,			  //
			NP_UserData, tm,					  //
			TAG_END								  //
		);
	}
	else
	{
		USBDEBUG ( "__Cmd_Start_Process : 13 : Task" );

		task = IExec->CreateTaskTags ( //
			"USB2 - Task Initialing",  //
			tm->tm_Prioity,			   //
			CmdStart_Entry,			   //
			tm->tm_StackSize,		   //
			AT_Param1, tm,			   //
			TAG_END					   //
		);
	}

	if ( task )
	{
		//		USBDEBUG( "__Cmd_Start_Process : 14 : TN    %p : Okay", tn );
		SEMAPHORE_OBTAIN ( &usbbase->usb_Task_Semaphore );
		NODE_ADDTAIL ( &usbbase->usb_Task_Header, tn );
		SEMAPHORE_RELEASE ( &usbbase->usb_Task_Semaphore );
		reply = FALSE;
	}
	else
	{
		//		USBDEBUG( "__Cmd_Start_Process : 15 : TN    %p : Failed", tn );
		// Failed to start Process, we need to reply
		tm->tm_Task = NULL;

		TASK_UNLOCK ( tn );

		TASK_FREE ( tn );
	}

bailout:

	return ( reply );
}

// --
