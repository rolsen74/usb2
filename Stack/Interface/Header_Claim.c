
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "usb2_all.h"

// --

SEC_CODE S32
__Interface_ClaimHeader ( struct USBBase * usbbase, struct RealRegister * reg, struct USB2_InterfaceHeader * ih )
{
	struct RealFunctionNode * fn;
	S32						  retval;

	USBDEBUG ( "Trying to claim Interface from Reg: %p, IH: %p", reg, reg->reg_Interface );

	retval = FALSE;

	// Check input and make sure it stays put
	if ( REGISTER_LOCK ( reg ) == LSTAT_Okay )
	{
		// Check input and make sure it stays put
		if ( INTERFACE_LOCKHEADER ( ih ) == LSTAT_Okay )
		{
			fn = ih->ih_Function;
			SEMAPHORE_OBTAIN ( &fn->fkt_Semaphore );

			SEMAPHORE_OBTAIN ( &usbbase->usb_LockSemaphore );

			while ( TRUE )
			{
				if ( ( fn != reg->reg_Function ) || ( reg->reg_FreeMe ) || ( fn->fkt_Detach )
				  || ( fn->fkt_FreeMe ) || ( fn->fkt_PortRecovery ) || ( fn->fkt_PowerRequest ) || ( fn->fkt_PowerState & ( USB2_PORT_POWER_BLOCKED | USB2_PORT_POWER_WAKE_PENDING ) ) )
				{
					USBERROR ( "__Interface_ClaimHeader : Wrong or detached function : FN    %p", fn );
					break;
				}

				// You are allowed to Claim Function and then Interfaces (same owner)
				// but you are NOT allowed to claim Interfaces and then Function
				if ( ( fn->fkt_Owner ) && ( fn->fkt_Owner != reg ) )
				{
					USBERROR ( "__Interface_ClaimHeader : Wrong Function Owner" );
					break;
				}

				// Should I allowed Owner claiming it self again??
				if ( ( ih->ih_Owner ) || ( ih->ih_Changing ) )
				{
					USBERROR ( "__Interface_ClaimHeader : Interface busy or already claimed" );
					break;
				}

				// hmm should I not Lock Reg instead?
				if ( INTERFACE_LOCKHEADER ( ih ) != LSTAT_Okay )
				{
					USBERROR ( "__Interface_ClaimHeader : Interface lock failed : IH    %p", ih );
					break;
				}

				fn->fkt_InterfaceClaimLocks++;
				ih->ih_Owner = reg;
				retval		 = TRUE;
				break;
			}

			SEMAPHORE_RELEASE ( &usbbase->usb_LockSemaphore );

			SEMAPHORE_RELEASE ( &fn->fkt_Semaphore );
			INTERFACE_UNLOCKHEADER ( ih );
		}
		else
		{
			USBERROR ( "__Interface_ClaimHeader : Invalid IH Node : IH    %p", ih );
		}

		REGISTER_UNLOCK ( reg );
	}
	else
	{
		USBERROR ( "__Interface_ClaimHeader : Invalid Reg Node : REG   %p", reg );
	}

	return ( retval );
}

// --
