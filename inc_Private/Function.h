
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef INC_PRIVATE_USB2_ALL_H
#error Include "usb2_all.h" first
#endif

#ifndef INC_PRIVATE_FUNCTION_H
#define INC_PRIVATE_FUNCTION_H

/***************************************************************************/

enum USB2_PortRecovery
{
	PORT_RECOVERY_NONE,
	PORT_RECOVERY_REQUESTED,
	PORT_RECOVERY_DRAINING,
	PORT_RECOVERY_READY
};

#include "USB2DesktopAlert.h"
#define USBNC_DFUDetach 0xff00
#define USBNC_PortPower 0xff01

struct USB2_PortPowerRequest
{
	struct USB2_NotifyMessage Notify;
	struct RealFunctionNode *Function;
	struct RealRequest *Transfer;
	U32 Port;
	U32 Operation;
	U32 Flags;
	U32 State;
	S32 Result;
};

struct USB2_DFUDetachRequest
{
	struct USB2_NotifyMessage Notify;
	struct RealFunctionNode *Function;
	struct RealRequest *Transfer;
	USB2_ID FunctionID;
	U32 Port;
	U32 Result;
	U16 Interface;
	U16 Timeout;
};

struct RealFunctionNode
{
	struct USB2_Function fkt_Public; // At the moment must be first, todo: do same as EPResource or ?
	U32					 fkt_StructID;
	S32					 fkt_Locks;
	U16					 fkt_Detach;
	U16					 fkt_FreeMe;
	//	struct USB2_TaskNode *			fkt_Task;
	struct USB2_ASync * fkt_ASync;
	struct USB2_ASync * fkt_DriverASync; // Published by the hub for the function lifetime
	// --
	S32					  fkt_ActiveIOReq;
	struct USB2_Semaphore fkt_Semaphore;
	//	struct USB2_ASync *				fkt_HUB_ASync;
	struct RealFunctionNode * fkt_Parent;
	struct USB2_DFUDetachRequest *fkt_DFUDetach;
	struct USB2_PortPowerRequest *fkt_PowerRequest;
	U32 fkt_PowerState;
	U64 fkt_PortRecoveryAfter;
	USB2_ID					  fkt_NotifyID;
	//	STR								fkt_ProcessName;

	U8 fkt_SelfPowered;
	U8 fkt_HubMultiTT;
	U8 fkt_HubDescriptorReady;
	U8 fkt_SSRxLanes;
	U8 fkt_SSTxLanes;
	U64 fkt_SSRxRate;
	U64 fkt_SSTxRate;
	U8 fkt_Initialized;
	U8 fkt_PortRecovery;
	U8 fkt_ObserveResume;
	U8 fkt_EnumFenced;
	U8 fkt_AudioHRLRetry;

	//	U8								fkt_NeedPromotion;
	//	U8								fkt_Freeing;				// Used by Unlock function
	//	U8								fkt_FreeAgain;				// Some resources have been freeing
	//	U8								fkt_Pad[2];

	U32 fkt_Tier;
	U32 fkt_Address;
	U32 fkt_HCDGeneration;
	U32 fkt_EnumEpoch;
	U32 fkt_PortNr;
	U32 fkt_ConfigCurrent;
	U32 fkt_LanguageID;

	U16 fkt_Class;
	U16 fkt_SubClass;
	U16 fkt_Protocol;
	//	U16								fkt_ConfigNr;

	U32 fkt_Speed; // Max Speed

	U16 * fkt_ManufacturerStr;
	S32	  fkt_ManufacturerStrLen;
	U16 * fkt_DeviceStr;
	S32	  fkt_DeviceStrLen;
	U16 * fkt_SerialStr;
	S32	  fkt_SerialStrLen;

	U32 fkt_HUB_Data; // Used by HUB

	char fkt_AlertDriver[DEVICE_ALERT_NAME_SIZE];
	U8 fkt_AlertAdded;

	//	struct USB2_Header				fkt_Drivers;				// Driver connect too this Fkt, USB2_DriverNode, use
	// dev_Process_Semaphore

	struct USB2_Node fkt_DriverNode; // HUB list
	struct USB2_Node fkt_GlobalNode; // Device list

	struct USB2_Header		 fkt_Configs;
	struct USB2_ConfigNode * fkt_Config_Active;
	U32						 fkt_Config_Desc_Size;
	struct USB2_Descriptor * fkt_Config_Desc_Buf;

	struct USB2_Device_Desc * fkt_DeviceDescriptor;
	U8 *fkt_BOSDescriptor;
	U8 *fkt_BillboardStrings;
	U32 fkt_BOSSize;
	U32 fkt_BillboardStringsSize;
	struct USB2_HUB_Desc *	  fkt_HUBDescriptor; // Only valid when HUB Device

	struct USB2_HCDNode *	   fkt_HCD;
	struct USB2_EndPointNode * fkt_ControlEndPoint;

	//	struct USB2_FunctionDriverNode *fkt_FunctionDriverNode;		// if AutoStarted via a Function Driver

	S32					  fkt_InterfaceClaimLocks;
	struct RealRegister * fkt_Owner;
	struct USB2_Header	  fkt_Registrations;
	//	S32								fkt_Locks;
	//	struct USB2_Header				fkt_ExpungedList;
	//	struct USB2_Node				fkt_ResourceTrackingNode;
};

S32 USB2_Function_Publish ( struct USBBase * usbbase, struct RealFunctionNode * fn );
static inline S32
USB2_Function_DownstreamOf( const struct RealFunctionNode *fn, const struct RealFunctionNode *hub )
{
	for ( fn = fn->fkt_Parent; fn; fn = fn->fkt_Parent )
	{
		if ( fn == hub )
		{
			return ( TRUE );
		}
	}

	return ( FALSE );
}

static inline S32
USB2_Function_UpstreamBlocked( const struct RealFunctionNode *fn )
{
	for ( fn = fn->fkt_Parent; fn; fn = fn->fkt_Parent )
	{
		if ( ( fn->fkt_Detach ) || ( fn->fkt_PortRecovery ) )
		{
			return ( TRUE );
		}
	}

	return ( FALSE );
}

S32 USB2_Config_ReservePower( struct USBBase *usbbase, struct RealFunctionNode *fn, U8 max_power );

void USB2_PortPower( struct USBBase *usbbase, USB2_ID id, struct USB2_PortPower *power );
U32 USB2_Driver_Matches ( struct USBBase * usbbase, USB2_ID id, U32 tag, STR buffer, U32 capacity );
void USB2_DFUDetach ( struct USBBase *usbbase, USB2_ID id, struct USB2_DFUDetach *detach );

/***************************************************************************/

#endif // INC_PRIVATE_FUNCTION_H
