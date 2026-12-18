
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

// 1 : Get CTRL EP Size
#include "Init__Get_EndPoint_Size.c"

// 2 : Get Device Descriptor
#include "Init__Get_Device_Desc.c"

// 3 : Get Device Stat
#include "Init__Get_Device_Stat.c"

// 4 : Get Config Size
#include "Init__Get_Config_Size.c"

// 5 : Get Config Descriptor
#include "Init__Get_Config_Desc.c"

// 6 : Get BOS capabilities
#include "Init__Get_BOS.c"
#include "../../inc_Private/USB2BulkDisplay.h"
#include "Init__Audio_HRL.c"
#include "Init__Set_Isoch_Delay.c"

// 7 : Get Lang/Strings
#include "Init__Get_Strings.c"

// --

SEC_CODE static void
__myMain ( struct USBBase * usbbase, PTR userdata, PTR in UNUSED )
{
	struct USB2_EPResource *  epr;
	struct RealFunctionNode * fn;
	struct USB2_IORequest *	  ioreq;
	struct USB2_SetupData *	  sd;
	struct RealRegister *	  reg;
	struct USB2_ConfigNode *  config;
	struct FunctionInit *	  init;

	U32 cfgval;
	S32 success;
	S32 config_selected;

	init	= userdata;
	fn		= init->fn;
	success = FALSE;
	config_selected = FALSE;

#ifdef DO_INFO
	{
		struct ExecIFace * IExec = usbbase->usb_IExec;
		IExec->Disable ();
		IExec->DebugPrintF ( "\nStartup new Init\n" );
		IExec->DebugPrintF ( "HCD Index   : %ld\n", fn->fkt_HCD->hn_HCDIndex );
		IExec->DebugPrintF ( "Tier        : %ld\n", fn->fkt_Tier );
		IExec->DebugPrintF ( "Addr Nr     : %ld\n", fn->fkt_Address );
		IExec->DebugPrintF ( "Port Nr     : %ld\n\n", fn->fkt_PortNr );
		IExec->Enable ();
	}
#endif

	USBDEBUG ( "__myMain (Init)          : Enter : FN    %p", fn );

	reg = NULL;

	// --

	if ( FUNCTION_VALID ( fn ) != VSTAT_Okay )
	{
		USBERROR ( "__myMain (Init)          : Invalid FN (%p)", fn );
		goto bailout;
	}

	if ( InitCancelled ( usbbase, fn, USB2Err_NoError ) )
	{
		goto bailout;
	}

	// --

	reg = REGISTER_REGISTERTAGS ( USB2Tag_Reg_Function, fn, USB2Tag_Reg_TimeOut, 2 * 1000000, USB2Tag_Reg_Title, "Init",
								  TAG_END );

	if ( REGISTER_VALID ( reg ) != VSTAT_Okay )
	{
		USBERROR ( "__myMain (Init)          : Error Registering Device" );
		goto bailout;
	}

	// --

	USBDEBUG ( "__myMain (Init) Running" );
	//	usbbase->usb_IExec->DebugPrintF( "\n##\n## YAY 1 - Register\n##\n\n" );

	epr	  = reg->reg_Public.Res_Control;
	ioreq = epr->IORequests[0];
	sd	  = epr->SetupData;

	/*
	** Get Control EndPoint size
	*/

	//	usbbase->usb_IExec->DebugPrintF( "\n##\n## YAY2 -- Get Control EndPoint Size\n##\n\n" );

	if ( ! __Get_EndPoint_Size ( epr, fn, ioreq, sd, usbbase ) )
	{
		USBERROR ( "Error: Get Control EndPoint size" );
		goto bailout;
	}

	/*
	** Get Full Device Descriptor
	*/

	//	usbbase->usb_IExec->DebugPrintF( "\n##\n## YAY3 -- Get Full Device Descriptor\n##\n\n" );

	if ( ! __Get_Device_Desc ( fn, ioreq, sd, usbbase ) )
	{
		USBERROR ( "Error: Get Full Device Descriptor" );
		goto bailout;
	}

#ifndef USB2_QUIET
	if ( fn->fkt_Parent )
	{
		usbbase->usb_IExec->DebugPrintF ( "USB Add : %04lX:%04lX addr %lu (HCD %lu hub %lu port %lu speed %lu)\n",
										  (U32)LE_SWAP16 ( fn->fkt_DeviceDescriptor->VendorID ),
										  (U32)LE_SWAP16 ( fn->fkt_DeviceDescriptor->DeviceID ), fn->fkt_Address,
										  fn->fkt_HCD->hn_HCDIndex, fn->fkt_Parent->fkt_Address, fn->fkt_PortNr, fn->fkt_Speed );
	}
#endif

	USBDEBUG ( "VendorID..: $%04lx", LE_SWAP16 ( fn->fkt_DeviceDescriptor->VendorID ) );
	USBDEBUG ( "ProdictID.: $%04lx", LE_SWAP16 ( fn->fkt_DeviceDescriptor->DeviceID ) );
	USBDEBUG ( "Class.....: $%02lx", fn->fkt_DeviceDescriptor->DeviceClass );
	USBDEBUG ( "SubClass..: $%02lx", fn->fkt_DeviceDescriptor->DeviceSubClass );
	USBDEBUG ( "Protocol..: $%02lx", fn->fkt_DeviceDescriptor->DeviceProtocol );

	/*
	** Get Device Status
	*/

	//	usbbase->usb_IExec->DebugPrintF( "\n##\n## YAY4 -- Get Device Status\n##\n\n" );

	if ( ! __Get_Device_Stat ( fn, ioreq, sd, usbbase ) )
	{
		USBERROR ( "Error: Get Device Status" );
		goto bailout;
	}

	fn->fkt_Class	 = fn->fkt_DeviceDescriptor->DeviceClass;
	fn->fkt_SubClass = fn->fkt_DeviceDescriptor->DeviceSubClass;
	fn->fkt_Protocol = fn->fkt_DeviceDescriptor->DeviceProtocol;

	/*
	** Get Config Descriptor
	*/

	//	usbbase->usb_IExec->DebugPrintF( "\n##\n## YAY5 -- Get Config Desc Size\n##\n\n" );

	if ( ! __Get_Config_Size ( fn, ioreq, sd, usbbase ) )
	{
		USBERROR ( "Error: Get Config Desc Size" );
		goto bailout;
	}

	/*
	** Get Full Config Descriptor
	*/

	//	usbbase->usb_IExec->DebugPrintF( "\n##\n## YAY6 -- Get Full Config Descriptor\n##\n\n" );

	if ( ! __Get_Config_Desc ( fn, ioreq, sd, usbbase ) )
	{
		USBERROR ( "Error: Get Full Config Desc" );
		goto bailout;
	}

	/*
	** Parse Config Descriptor we got
	*/

	//	usbbase->usb_IExec->DebugPrintF( "\n##\n## YAY7 -- Parse Config Desc\n##\n\n" );

	if ( ! __Audio_HRL( usbbase, fn, ioreq, sd, &config_selected ) )
	{
		goto bailout;
	}

	// Build full Descriptor setup
	if ( ! CONFIG_PARSE ( fn ) )
	{
		USBERROR ( "Error: Parsing Config failed" );
		goto bailout;
	}

	if ( fn->fkt_Speed >= USBSPEED_Super )
	{
		__Set_Isoch_Delay( usbbase, fn, ioreq, sd );
	}

	//	usbbase->usb_IExec->DebugPrintF( "\n##\n## YAY8 -- Set Config\n##\n\n" );

	SEMAPHORE_OBTAIN ( &usbbase->usb_LockSemaphore );

	config = fn->fkt_Configs.uh_Head;
	cfgval = config ? config->cfg_Number : 0;

	SEMAPHORE_RELEASE ( &usbbase->usb_LockSemaphore );

	// Set Config
	if ( ( ! cfgval ) || ( ! CONFIG_SET ( fn, config_selected ? NULL : (PTR)ioreq, cfgval ) ) )
	{
		USBERROR ( "Error: Set Config failed" );
		goto bailout;
	}

	if ( ( fn->fkt_Class == USBCLASS_HUB ) && ( ! __Get_Device_Stat( fn, ioreq, sd, usbbase ) ) )
	{
		goto bailout;
	}

	/*
	** Get HUB Descriptor Buffer
	*/

	if ( fn->fkt_Class == USBCLASS_HUB )
	{
		fn->fkt_HUBDescriptor = MEM_ALLOCIOBUFFER ( 256, TRUE );

		if ( ! fn->fkt_HUBDescriptor )
		{
			USBERROR ( "Error: Allocating memory" );
			goto bailout;
		}
	}

	/*
	** Get Language Descriptor
	*/

	//	usbbase->usb_IExec->DebugPrintF( "\n##\n## YAY9 -- Get Strings\n##\n\n" );

	if ( ( ( fn->fkt_Class == USBCLASS_Billboard_Device ) ||
		  ( ( fn->fkt_Class == USBCLASS_HUB ) && ( fn->fkt_Speed >= USBSPEED_Super ) ) ||
			( ( LE_SWAP16( fn->fkt_DeviceDescriptor->USBVers ) >= 0x0201 ) &&
				( USB2_BDPHasInterface( (const U8 *) fn->fkt_Config_Desc_Buf, fn->fkt_Config_Desc_Size ) ) ) ) &&
		( ! fn->fkt_BOSDescriptor ) )
	{
		__Get_BOS( fn, ioreq, sd, usbbase );
	}

	if ( ! __Get_Strings ( fn, ioreq, sd, usbbase ) )
	{
		USBDEBUG ( "Device detached while reading strings" );
		goto bailout;
	}

	success = TRUE;

bailout:

	// --

	USBDEBUG ( "__myMain (Init)          : Unregister %p", reg );

	REGISTER_UNREGISTER ( reg );

	init->Success = success;

	// -- Exit

	USBDEBUG ( "__myMain (Init)          : Leave" );

	return;
}

// --
