
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "usb2_all.h"

// --

SEC_CODE static S32 __Get_Status( 
		struct USB2_SetupData *sd, 
UNUSED	struct USB2_HCDNode *hn, 
UNUSED	struct USBBase *usbbase,
		PTR buffer, 
		U32 *max )
{
S32 err;
U16 val;

	err = USB2Err_Host_Stall;

	/**/ if	( sd->RequestType == ( REQTYPE_Read | REQTYPE_Standard | REQTYPE_Device ))
	{
		struct USB2_DeviceStatus *devstat = buffer;

		// Get Device Status

		USBDEBUG( "RootHUB : CTRL Read : Get Device Status" );

		val  = USBSTATUS_Device_SelfPowered;
//		val |= USBSTATUS_Device_RemoteWakeup;
		devstat->Stat = LE_SWAP16( val );

		*max = sizeof( struct USB2_DeviceStatus );

		err = USB2Err_NoError;
	}
	else if	( sd->RequestType == ( REQTYPE_Read | REQTYPE_Standard | REQTYPE_Interface ))
	{
		struct USB2_InterfaceStatus *ifcstat = buffer;

		// Get Interface Status

		USBDEBUG( "RootHUB : CTRL Read : Get Interface Status" );

		val = 0;
		ifcstat->Stat = LE_SWAP16( val );

		*max = sizeof( struct USB2_InterfaceStatus );

		err = USB2Err_NoError;
	}
	else if	( sd->RequestType == ( REQTYPE_Read | REQTYPE_Standard | REQTYPE_EndPoint ))
	{
		struct USB2_EndPointStatus *epstat = buffer;

		// Get EndPoint Status

		USBDEBUG( "RootHUB : CTRL Read : Get EndPoint Status" );

		val = 0;
		epstat->Stat = LE_SWAP16( val );

		*max = sizeof( struct USB2_EndPointStatus );

		err = USB2Err_NoError;
	}
	else if	( sd->RequestType == ( REQTYPE_Read | REQTYPE_Class | REQTYPE_Device ))
	{
		struct USB2_HUBStatus *hubstat = buffer;
		U32 status;

		// Get HUB Status

		USBDEBUG( "RootHUB : CTRL Read : Get HUB Status" );

		// --

		status = hn->HCD_Functions.Hub_Get_Status ? hn->HCD_Functions.Hub_Get_Status( hn ) : 0;

		hubstat->wHubStatus = LE_SWAP16( (U16) status );
		hubstat->wHubChange = LE_SWAP16( (U16) ( status >> 16 ) );

		*max = sizeof( struct USB2_HUBStatus );

		err = USB2Err_NoError;
	}
	else if ( sd->RequestType == ( REQTYPE_Read | REQTYPE_Class | REQTYPE_Other ))
	{
		struct USB2_PortStatus *portstat = buffer;
		U32 status;
		U16 wIndex;
		U32 port;
		
		// Get Port Status
		
		// The HCD's return HUBF_ flags, we here converts them into HUB Port flags
		// So the RootHub understands the Flags

		wIndex = LE_SWAP16( sd->Index );
		port = ( wIndex & 0x00ff );

		if ( ( ! port ) || ( port > hn->hn_HUB_NumPorts ) )
		{
			return ( USB2Err_Host_Stall );
		}

		// Get HCD Driver Port Status
		if ( hn->HCD_Functions.Port_Get_Status )
		{
			USBDEBUG( "RootHUB : CTRL Read : PORT_GET_STATUS : Port #%ld", port );

			status = hn->HCD_Functions.Port_Get_Status( hn, port );
		}
		else
		{
			USBERROR( "RootHUB : CTRL Read : PORT_GET_STATUS : Not Implemented in HCD" );

			status = 0;
		}

		val = 	(( status &	HUBF_Status_Connection )	? PORTSTATF_Connection	: 0 ) |
				(( status &	HUBF_Status_Enable )		? PORTSTATF_Enable		: 0 ) |
				(( status &	HUBF_Status_Suspend )		? PORTSTATF_Suspend		: 0 ) |
				(( status &	HUBF_Status_Over_Current )	? PORTSTATF_Over_Current: 0 ) |
				(( status &	HUBF_Status_Reset )			? PORTSTATF_Reset		: 0 ) |
				(( status &	HUBF_Status_Power )			? PORTSTATF_Power		: 0 ) |
				(( status &	HUBF_Status_Low_Speed )		? PORTSTATF_Low_Speed	: 0 ) |
				(( status &	HUBF_Status_High_Speed )	? PORTSTATF_High_Speed	: 0 ) |
				(( status &	HUBF_Status_Test )			? PORTSTATF_Test		: 0 ) |
				(( status &	HUBF_Status_Indicator )		? PORTSTATF_Indicator	: 0 ) ;

		if ( status & HUBF_Status_Super_Speed )
		{
			val &= ~( PORTSTATF_SS_LINK_STATE | PORTSTATF_Low_Speed | PORTSTATF_High_Speed );
		val |= PORTSTATF_Super_Speed | ( ( ( status & HUBF_SS_LINK_MASK ) >> HUBF_SS_LINK_SHIFT ) << 5 );

		if ( status & HUBF_Status_Power )
		{
			val |= PORTSTATF_Power_SS;
		}
		}

		portstat->wPortStatus = LE_SWAP16( val );

		if ( hn->hn_RescanPort[port] )
		{
			status |= HUBF_Chg_Connection;
		}

		val =	(( status &	HUBF_Chg_Connection )	? PORTCHGF_Connection	: 0 ) |
				(( status &	HUBF_Chg_Enable )		? PORTCHGF_Enable		: 0 ) |
				(( status &	HUBF_Chg_Suspend )		? PORTCHGF_Suspend		: 0 ) |
				(( status &	HUBF_Chg_Over_Current )	? PORTCHGF_Over_Current : 0 ) |
				(( status & HUBF_Chg_Reset ) ? PORTCHGF_Reset : 0 ) |
				(( status & HUBF_Chg_Warm_Reset ) ? PORTCHGF_BH_PORT_RESET : 0 ) |
				(( status & HUBF_Chg_Link_State ) ? PORTCHGF_PORT_LINK_STATE : 0 ) |
				(( status & HUBF_Chg_Config_Error ) ? PORTCHGF_PORT_CONFIG_ERROR : 0 );

		portstat->wPortChange = LE_SWAP16( val );

		*max = sizeof( struct USB2_PortStatus );

		err = USB2Err_NoError;
	}
	else
	{
		USBDEBUG( "RootHUB : CTRL Read : Unknown Request Type $%04lx", (U32) sd->RequestType );
	}

	return( err );
}

// --
