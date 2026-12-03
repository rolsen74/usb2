
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "usb2_all.h"
#include "HUB.h"

// --

SEC_CODE S32
HUB_Select_TT( struct USBBase *usbbase, struct intern *in )
{
	struct USB2_ConfigNode *config;
	struct USB2_InterfaceGroup *group;
	struct USB2_InterfaceHeader *header;
	struct USB2_InterfaceNode *alternate;
	struct USB2_EndPointNode *endpoint;
	struct RealFunctionNode *fn;
	struct USB2IFace *usb2;

	S32 changed;
	S32 safe;

	fn = in->Function;
	usb2 = in->StartMsg->IUSB2;
	config = fn->fkt_Config_Active;

	if ( ( ! fn->fkt_Tier ) || ( fn->fkt_Speed != USBSPEED_High ) || ( fn->fkt_Protocol != 2 ) || ( ! config ) ||
		( ( ! in->HCDNode->hn_IsEHCI ) && ( in->HCDNode->hn_HCDType != HCDTYPE_XHCI ) ) )
	{
		return ( TRUE );
	}

	for ( group = Header_Head( &config->cfg_InterfaceGroups ); group; group = Node_Next( group ) )
	{
		for ( header = Header_Head( &group->ig_Group ); header; header = Node_Next( header ) )
		{
			for ( alternate = Header_Head( &header->ih_AltSettings ); alternate; alternate = Node_Next( alternate ) )
			{
				if ( ( ! alternate->in_Descriptor ) || ( alternate->in_Descriptor->InterfaceClass != USBCLASS_HUB ) ||
					( alternate->in_Descriptor->InterfaceProtocol != 2 ) )
				{
					continue;
				}

				for ( endpoint = Header_Head( &alternate->in_EndPoints ); endpoint; endpoint = Node_Next( endpoint ) )
				{
					if ( ( endpoint->ep_Type == EPATT_Type_Interrupt ) && ( endpoint->ep_Direction == EPDIR_In ) &&
						( endpoint->ep_MaxPacketSize >= in->StatusBytes ) )
					{
						if ( ! INTERFACE_CLAIMHEADER( in->Register, header ) )
						{
							return ( FALSE );
						}

						changed = usb2->USB2_Ifc_SetAlt( &in->Register->reg_Public, &header->ih_Public, alternate->in_AltNumber );

						INTERFACE_DECLAIMHEADER( in->Register, header );

						SEMAPHORE_OBTAIN( &usbbase->usb_LockSemaphore );

						safe = ( ! fn->fkt_PortRecovery ) && ( ! fn->fkt_Detach ) && ( ! header->ih_Changing );
						fn->fkt_HubMultiTT = changed && safe;

						SEMAPHORE_RELEASE( &usbbase->usb_LockSemaphore );

						if ( fn->fkt_HubMultiTT )
						{
							in->StatusEndpoint = EPADR_Dir_In | endpoint->ep_Number;

							USBDEBUG( "HUB: address %lu enabled per-port transaction translators", fn->fkt_Address );
						}

						return ( safe );
					}
				}
			}
		}
	}

	return ( TRUE );
}

// --
