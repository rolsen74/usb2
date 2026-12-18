
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef INC_PRIVATE_USB2_ALL_H
#define INC_PRIVATE_USB2_ALL_H

/***************************************************************************/

#define __NOLIBBASE__
#define __NOGLOBALIFACE__

#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/expansion.h>
#include <proto/input.h>
#include <proto/intuition.h>
#include <proto/mounter.h>
#include <proto/usb2.h>
#include <proto/utility.h>
#include <proto/timer.h>

#include <devices/input.h>
#include <devices/newstyle.h>
#include <devices/scsidisk.h>
#include <devices/trackdisk.h>
#include <devices/hardblocks.h>

#include "scsi/scsi.h"
#include "scsi/devtypes.h"

#include <stdarg.h>
#include <stddef.h>

// --

#include "inc_Private/usb2_IDs.h"
#include "inc_Private/usb2_Debug.h"
#include "inc_Private/usb2_Node.h"
#include "inc_Private/usb2_Signal.h"
#include "inc_Private/usb2_Semaphore.h"
#include "inc_Private/usb2_MsgPort.h"
#include "inc_Private/usb2_ASync.h"
#include "inc_Private/usb2_Misc.h"

#include "inc_Private/Command.h"
#include "inc_Private/EndPoint.h"
#include "inc_Private/Function.h"
#include "inc_Private/Interface.h"
#include "inc_Private/Config.h"
#include "inc_Private/Task.h"
#include "inc_Private/HCD_EHCI.h"
#include "inc_Private/HCD_OHCI.h"
#include "inc_Private/HCD_UHCI.h"
#include "inc_Private/HCD_XHCI.h"
#include "inc_Private/HCD.h"
#include "inc_Private/HID.h"
#include "inc_Private/HUB.h"
#include "inc_Private/Memory.h"
#include "inc_Private/Notify.h"
#include "inc_Private/IORequest.h"
#include "inc_Private/Register.h"
#include "inc_Private/Device.h"
#include "inc_Private/FDriver.h"
#include "inc_Private/Driver.h"

// --

#define DRIVERDIR		"libs:USB2"

// --

/* ExecBase lives at absolute address 4 in the AmigaOS ABI. */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Warray-bounds"
static inline struct ExecIFace *USB2_GetExecIFace( void )
{
	return ( (struct ExecIFace *)( *(struct ExecBase **)4 )->MainInterface );
}
#pragma GCC diagnostic pop

// --

#ifdef DO_PANIC

#define TASK_NAME_ENTER(x)	\
	PTR UNUSED ____OLD = USB2_GetExecIFace()->FindTask(NULL)->tc_Node.ln_Name; \
	USB2_GetExecIFace()->FindTask(NULL)->tc_Node.ln_Name=(PTR)(x);

#define TASK_NAME_SET(x)	\
	USB2_GetExecIFace()->FindTask(NULL)->tc_Node.ln_Name=(PTR)(x);

#define TASK_NAME_LEAVE()		\
	USB2_GetExecIFace()->FindTask(NULL)->tc_Node.ln_Name=____OLD;

#else

#define TASK_NAME_ENTER(x)
#define TASK_NAME_SET(x)
#define TASK_NAME_LEAVE()

#endif

#ifdef SECTION_NAME
	#define SEC_CODE	__attribute__(( section( ".text." SECTION_NAME )))
//	#define SEC_RWDATA	__attribute__(( section( ".data." SECTION_NAME )))
//	#define SEC_RODATA	__attribute__(( section( ".rodata." SECTION_NAME )))

//	data do not have a problem with size, can easy fit.. so put into same sections
	#define SEC_RWDATA	__attribute__(( section( ".data" )))
	#define SEC_RODATA	__attribute__(( section( ".rodata" )))
#else
	#define SEC_CODE
	#define SEC_RWDATA
	#define SEC_RODATA
#endif

// --
// Valid Status (Test)
// for xx_VALID() functions

enum VSTAT
{
	VSTAT_Error,			// Invalid Structure Pointer
	VSTAT_Null,				// NULL Pointer
	VSTAT_Okay,				// Valid Struct
};

// --
// Lock Status
// for xx_LOCK() functions

enum LSTAT
{
	LSTAT_Error,			// Invalid Structure Pointer
	LSTAT_Null,				// NULL Pointer, nothing done
	LSTAT_Okay,				// We locked Struct
};

// --
// Free Status
// for xx_FREE() functions

enum FSTAT
{
	FSTAT_Error,			// Invalid Structure Pointer
	FSTAT_Null,				// NULL Pointer, nothing done
	FSTAT_Locked,			// Unable to Free, proberly locked
	FSTAT_Okay,				// We were able to Free Structure
};

// --
// FDriver Stat

enum FDSTAT
{
	FDSTAT_Error,
	FDSTAT_Not_Found,
	FDSTAT_Found,
};

// --
// Device Commands

#define CMD_AddFunction			256		// Internal Command
#define CMD_RemFunction			257		// Internal Command

struct CMD_AddFunctionData
{
	struct RealFunctionNode *	Parent;
	U32							Speed;
	U32							Port;
	struct RealFunctionNode *	Result;
};

// --
// Build Protos

SEC_CODE struct USB2_InterfaceHeader *Interface_LockPublished( struct USBBase *usbbase, const struct USB2_Interface *ifc, const USB2_ID *id );
SEC_CODE void USB2_DriverWorkerResult( struct USBBase *usbbase, struct USB2_DriverMessage *msg, U32 result );
SEC_CODE S32 USB2_PromoteWorker( struct USBBase *usbbase, const struct USB2_WorkerHandoff *handoff );
SEC_CODE void USB2_Bind_Enumerated( struct USBBase *usbbase );
SEC_CODE S32 USB2_FullBoot_Wait( struct USBBase *usbbase );
SEC_CODE void USB2_Stop_Device_Alerts( struct USBBase *usbbase );
SEC_CODE void USB2_Wait_Desktop_Alerts( struct DOSIFace *IDOS );
SEC_CODE void USB2_Alert_Device_Added( struct USBBase *usbbase, struct RealFunctionNode *fn );
SEC_CODE void USB2_Alert_Device_Removed( struct USBBase *usbbase, struct RealFunctionNode *fn );
SEC_CODE void USB2_Alert_Driver_Bound( struct RealFunctionNode *fn, const char *title );
SEC_CODE void USB2_Set_Device_Alerts( struct USBBase *usbbase, const struct USB2_NotificationPrefs *prefs, U32 legacy );
SEC_CODE U32 USB2_Get_Device_Alerts( struct USBBase *usbbase, struct USB2_NotificationPrefs *prefs );
#include <devices/usb2deviceprefs.h>
SEC_CODE U32 USB2_GetAHIPlaybackVolume( struct USBBase *usbbase, U32 unit );
SEC_CODE S32 USB2_SetAHIPlaybackVolume( struct USBBase *usbbase, U32 unit, U32 level, U32 save, U32 expected, BOOL preserveMute );
SEC_CODE S32 USB2_SetAHIPlaybackRoute( struct USBBase *usbbase, const struct USB2_AHIPlaybackRouteUpdate *update );
SEC_CODE void USB2_LoadDevicePrefs( struct USBBase *usbbase );
SEC_CODE void USB2_GetDevicePrefs( struct USBBase *usbbase, struct USB2_DevicePrefs *prefs );
SEC_CODE S32 USB2_SetDevicePrefs( struct USBBase *usbbase, const struct USB2_DevicePrefs *prefs );
SEC_CODE void USB2_GetDevicePolicy( struct USBBase *usbbase, const struct USB2UnitIdentity *identity,
	struct USB2_DevicePolicy *policy, struct USB2_DeviceDefaults *defaults );
#ifdef DRV_HID
SEC_CODE U32 HID_PID_Snapshot( struct USBBase *usbbase, USB2_ID id, PTR buffer, U32 capacity, U32 extended );
SEC_CODE U32 HID_PID_Pools( struct USBBase *usbbase, USB2_ID id, PTR buffer, U32 capacity, U32 extended );
SEC_CODE U32 HID_PID_Submit( struct USBBase *usbbase, USB2_ID id, PTR buffer, U32 size, U32 raw );
SEC_CODE U32 HID_Set_Registered_Buttons( struct USBBase *usbbase, USB2_ID id, PTR buffer, U32 size );
SEC_CODE void HID_Registered_Buttons( struct USBBase *usbbase, struct RealRegister *reg, U32 buttons );
SEC_CODE U32 HID_Raw_Descriptor( struct USBBase *usbbase, USB2_ID id, PTR buffer, U32 capacity );
SEC_CODE U32 HID_PID_SubmitAllocate( struct USBBase *usbbase, USB2_ID id, PTR buffer, U32 size );
SEC_CODE U32 HID_PID_States( struct USBBase *usbbase, USB2_ID id, PTR buffer, U32 capacity );
SEC_CODE U32 HID_Raw_Snapshot( struct USBBase *usbbase, USB2_ID id, PTR buffer, U32 capacity );
SEC_CODE U32 HID_PID_SubmitGain( struct USBBase *usbbase, USB2_ID id, PTR buffer, U32 size );
SEC_CODE void HID_Set_NumLock( struct USBBase *usbbase, U32 mode, S32 live );
SEC_CODE void HID_Set_CapsLock( struct USBBase *usbbase, U32 mode, S32 live );
#endif
SEC_CODE void USB2_FullBoot_Complete( struct USBBase *usbbase, S32 ready );
SEC_CODE void USB2_DeviceQuery( struct IOStdReq *ioreq, U16 type, const U16 *commands );
SEC_CODE PTR Memory_AllocIOBuffer( struct USBBase *usbbase, U32 length );
SEC_CODE void Memory_FreeIOBuffer( struct USBBase *usbbase, PTR mem );
SEC_CODE U32 Memory_IOBufferPhysical( struct USBBase *usbbase, PTR mem, U32 length );
SEC_CODE S32 Memory_Snapshot( struct USBBase *usbbase, struct USB2_MemoryUsage *usage );
SEC_CODE U32 Memory_Pool_Snapshot( struct USBBase *usbbase, PTR buffer, U32 capacity );

static inline U32
USB2_RequestTimeLeft( struct USBBase *usbbase, const struct RealRequest *ioreq )
{
	struct TimeVal time;

	U64 now;

	if ( ! ioreq->req_Deadline )
	{
		return ( ~0U );
	}

	usbbase->usb_ITimer->GetUpTime( &time );

	now = (U64) time.Seconds * 1000000 + time.Microseconds;

	return ( now < ioreq->req_Deadline ? MIN( ioreq->req_Deadline - now, ~0U ) : 0 );
}

#ifdef DRV_MSD
SEC_CODE S32 MSD_CreateDevice( struct USBBase *usbbase );
SEC_CODE U32 MSD_QuirkSnapshot( struct USBBase *usbbase, PTR buffer, U32 capacity );
SEC_CODE U32 MSD_SetQuirkOverrides( struct USBBase *usbbase, const struct USB2_MSDQuirkOverride *edits, U32 bytes );
#endif

#define USB2_CREATEFUNC(ret_type, name, ...)	ret_type __##name(__VA_ARGS__)
#include "usb2_Protos.h"
#undef USB2_CREATEFUNC

// --

/***************************************************************************/

#endif
