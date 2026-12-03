
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "usb2_all.h"
#include "HID.h"

// --

SEC_CODE static void
AddPoolFields( struct HID_ReportLayout *layout, struct pintern *pi, U32 offset )
{
	struct HID_UsageNode *un;

	static const U32 usages[HID_PID_POOL_FIELDS] = { 0x000f0080, 0x000f0083, 0x000f00a9, 0x000f00aa };
	U32 index;
	U32 position;
	U32 count;
	U32 span;
	U32 width;
	U32 last;
	U32 first;
	U32 maximum;

	if ( ( pi->pool_nested ) || ( pi->pool_delimiter ) ||
		( ( layout->PIDPoolCollection ) && ( layout->PIDPoolCollection != pi->pool_collection ) ) )
	{
		layout->PIDPoolAmbiguous = TRUE;

		return;
	}

	layout->PIDPoolCollection = pi->pool_collection;

	if ( ( pi->uval & 0x103 ) != 2 )
	{
		return;
	}

	count = pi->gn->ReportCount;
	width = pi->gn->ReportSize;
	position = 0;
	last = 0;

	for ( un = Header_Head( &pi->usages ); ( un ) && ( position < count ); un = Node_Next( un ) )
	{
		// Resolve short usages on the page active at the Feature item.
		first = ( un->Extended & 1 ) ? un->Min : pi->gn->UsagePage | ( un->Min & 0xffff );
		maximum = ( un->Extended & 2 ) ? un->Max : pi->gn->UsagePage | ( un->Max & 0xffff );

		if ( maximum < first )
		{
			layout->PIDPoolAmbiguous = TRUE;

			return;
		}

		span = MIN( (U64) maximum - first + 1, count - position );
		last = first + span - 1;

		for ( index = 0; index < HID_PID_POOL_FIELDS; index++ )
		{
			if ( ( usages[index] < first ) || ( usages[index] > last ) )
			{
				continue;
			}

			// HID repeats the final usage when it declares fewer usages than fields.
			if ( ( layout->PIDPoolSize[index] ) || ( width > 32 ) ||
				( ( usages[index] == last ) && ( position + span < count ) && ( ! Node_Next( un ) ) ) )
			{
				layout->PIDPoolAmbiguous = TRUE;

				return;
			}

			layout->PIDPoolOffset[index] = offset + ( position + ( usages[index] - first ) ) * width;
			layout->PIDPoolSize[index] = width;
		}

		position += span;
	}
}

// --

SEC_CODE static U32
GainUsage( U32 page, U32 usage, U8 extended )
{
	return ( extended ? usage : page | ( usage & 0xffff ) );
}

// --

SEC_CODE static void
AddGainField( struct HID_ReportLayout *layout, struct pintern *pi, U32 offset )
{
	struct HID_UsageNode *first_usage;
	struct HID_UsageNode *un;

	U32 first;
	U32 last;
	U32 width;

	first_usage = Header_Head( &pi->usages );
	width = pi->gn->ReportSize;

	if ( ( pi->pool_delimiter ) || ( pi->usageflag ) )
	{
		layout->PIDGainAmbiguous = TRUE;

		return;
	}

	for ( un = first_usage; un; un = Node_Next( un ) )
	{
		first = GainUsage( pi->gn->UsagePage, un->Min, un->Extended & 1 );

		last = GainUsage( pi->gn->UsagePage, un->Max, un->Extended & 2 );

		if ( first > last )
		{
			layout->PIDGainAmbiguous = TRUE;

			return;
		}

		if ( ( first <= 0x000f007e ) && ( last >= 0x000f007e ) )
		{
			if ( ( pi->level != pi->gain_depth ) || ( layout->PIDGainSize ) ||
				( first != 0x000f007e ) || ( last != first ) || ( un != first_usage ) || ( Node_Next( un ) ) ||
				( ( pi->uval & 0x187 ) != 2 ) || ( pi->gn->ReportCount != 1 ) || ( ! width ) || ( width > 32 ) ||
				( pi->gn->LogicalBounds != 3 ) || ( pi->gn->MinLogical < 0 ) ||
				( pi->gn->MaxLogical < pi->gn->MinLogical ) || ( (U64) pi->gn->MaxLogical >= ( (U64) 1 << width ) ) )
			{
				layout->PIDGainAmbiguous = TRUE;

				return;
			}

			layout->PIDGainOffset = offset;
			layout->PIDGainSize = width;
			layout->PIDGainMinimum = pi->gn->MinLogical;
			layout->PIDGainMaximum = pi->gn->MaxLogical;
		}
	}
}

// --

SEC_CODE static void
AddTouchFeature( struct HID_ReportLayout *layout, struct pintern *pi, U32 offset )
{
	struct HID_UsageNode *un;

	U32 target;
	U32 item;
	U32 count;
	U32 index;
	U32 width;

	width = pi->gn->ReportSize;
	item = 0;

	if ( pi->rn->UsageID == HID_USAGE_CONFIGURATION )
	{
		if ( ( width < 2 ) || ( pi->gn->MinLogical > 3 ) || ( pi->gn->MaxLogical < 3 ) )
		{
			return;
		}

		target = 0x000d0052;
	}
	else if ( ( ( pi->rn->UsageID == HID_USAGE_TOUCH_SCREEN ) || ( pi->rn->UsageID == HID_USAGE_TOUCH_PAD ) ) &&
		( pi->gn->MinLogical >= 0 ) )
	{
		target = 0x000d0055;
	}
	else
	{
		return;
	}

	for ( un = Header_Head( &pi->usages ); ( un ) && ( item < pi->gn->ReportCount ); un = Node_Next( un ) )
	{
		count = MIN( (U64) un->Max - un->Min + 1, pi->gn->ReportCount - item );

		if ( ( target >= un->Min ) && ( target - un->Min < count ) )
		{
			index = item + ( target - un->Min );

			if ( ( layout->TouchModeSize ) || ( layout->TouchMaximumSize ) ||
				( ( target == un->Max ) && ( ! Node_Next( un ) ) && ( item + count < pi->gn->ReportCount ) ) )
			{
				layout->TouchFeatureAmbiguous = TRUE;

				return;
			}

			if ( target == 0x000d0052 )
			{
				layout->TouchModeOffset = offset + index * width;
				layout->TouchModeSize = width;
				layout->TouchModeStandalone = pi->gn->ReportCount == 1;
			}
			else
			{
				layout->TouchMaximumOffset = offset + index * width;
				layout->TouchMaximumSize = width;
			}
		}

		item += count;
	}
}

// --

SEC_CODE static S32
AddField( struct USBBase *usbbase, struct HIDData *hd, struct pintern *pi, enum HID_ReportType type )
{
	struct HID_ReportNode *rn;
	struct HID_ReportLayout *layout;
	struct HID_BitNode *bn;
	struct HID_UsageNode *un;

	U64 size;
	U32 id;
	U32 offset;

	rn = pi->rn;
	id = pi->gn->ReportID;
	size = (U64) pi->gn->ReportCount * pi->gn->ReportSize;

	if ( ( ! rn ) || ( ! size ) || ( size > HID_MAX_REPORT_BYTES * 8 ) )
	{
		return ( TRUE );
	}

	layout = hd->Layouts[id];

	if ( ! layout )
	{
		layout = MEM_ALLOCVEC( sizeof( *layout ), TRUE );

		if ( ! layout )
		{
			hd->AllocationFailed = TRUE;

			return ( TRUE );
		}

		hd->Layouts[id] = layout;
	}

	offset = layout->Bits[type];

	if ( ! offset )
	{
		offset = id ? 8 : 0;
		layout->Owner[type] = rn;
	}

	if ( ( layout->Owner[type] != rn ) || ( offset + size > HID_MAX_REPORT_BYTES * 8 ) )
	{
		return ( TRUE );
	}

	layout->Bits[type] = offset + size;

	if ( ( type == HID_Report_Feature ) && ( ! ( pi->uval & 1 ) ) && ( layout->PIDFeatureDataItems < 2 ) )
	{
		layout->PIDFeatureDataItems++;
	}

	if ( pi->ignored_depth )
	{
		return ( FALSE );
	}

	if ( ( type == HID_Report_Input ) && ( pi->pid_state_depth ) && ( ! ( pi->uval & 1 ) ) )
	{
		layout->HasPIDState = TRUE;
	}

	if ( ( type == HID_Report_Feature ) && ( ( pi->uval & 0x107 ) == 2 ) && ( pi->gn->ReportSize <= 8 ) )
	{
		AddTouchFeature( layout, pi, offset );
	}

	if ( ( type == HID_Report_Feature ) && ( pi->pool_depth ) && ( ! ( pi->uval & 1 ) ) )
	{
		AddPoolFields( layout, pi, offset );
	}

	if ( ( type == HID_Report_Feature ) && ( ! ( pi->uval & 1 ) ) )
	{
		if ( pi->gain_depth )
		{
			AddGainField( layout, pi, offset );
		}
	}

	if ( ( type != HID_Report_Input ) && ( ! ( pi->uval & 1 ) ) )
	{
		for ( un = Header_Head( &pi->usages ); un; un = Node_Next( un ) )
		{
			if ( ( un->Min >> 16 ) == 0x0f )
			{
				break;
			}
		}

		if ( ( un ) || ( pi->pid_depth ) || ( pi->pool_depth ) || ( pi->gain_depth ) )
		{
			layout->PIDTypes |= 1U << type;
			rn->GamepadPID |= ( type == HID_Report_Output ) ? USB2_GAMEPAD_PID_OUTPUT : USB2_GAMEPAD_PID_FEATURE;
			hd->GamepadPID |= rn->GamepadPID;
		}
	}

	// Retain decoded fields while counting the space used by padding.
	if ( ( type == HID_Report_Feature ) || ( pi->uval & 0x101 ) || ( ! pi->usages.uh_Head ) )
	{
		return ( FALSE );
	}

	if ( pi->gn->ReportSize > 32 )
	{
		return ( TRUE );
	}

	bn = Node_Bit_Alloc( usbbase );

	if ( ! bn )
	{
		hd->AllocationFailed = TRUE;

		return ( TRUE );
	}

	bn->BitOffset = offset;
	bn->BitCount = pi->gn->ReportCount;
	bn->BitSize = pi->gn->ReportSize;
	bn->ReportID = id;
	bn->Flags = pi->uval;
	bn->MinLogical = pi->gn->MinLogical;
	bn->MaxLogical = pi->gn->MaxLogical;
	bn->Touch_Finger = ( pi->finger_depth ) ? pi->finger_count : 0;

	while ( ( un = NODE_REMHEAD( &pi->usages ) ) )
	{
		if ( ( type == HID_Report_Input ) && ( ( un->Min >> 16 ) == 0x0c ) )
		{
			layout->HasMedia = TRUE;
		}

		NODE_ADDTAIL( &bn->UsageHeader, un );
	}

	NODE_ADDTAIL( ( type == HID_Report_Input ) ? &rn->BitHeader : &rn->OutputHeader, bn );

	return ( FALSE );
}

// --

SEC_CODE S32
Report_Parse_Main( struct USBBase *usbbase, struct HIDData *hd, struct pintern *pi )
{
	struct HID_UsageNode *un;

	S32 error;
	U32 usage;

	error = FALSE;

	if ( pi->delimiter_open )
	{
		return ( TRUE );
	}

	for ( un = Header_Head( &pi->usages ); un; un = Node_Next( un ) )
	{
		un->Min = GainUsage( pi->gn->UsagePage, un->Min, un->Extended & 1 );
		un->Max = GainUsage( pi->gn->UsagePage, un->Max, un->Extended & 2 );
		un->Extended = 3;

		if ( un->Min > un->Max )
		{
			return ( TRUE );
		}
	}

	switch ( pi->bTag )
	{
		case 8: // Input
			error = AddField( usbbase, hd, pi, HID_Report_Input );
			break;

		case 9: // Output
			error = AddField( usbbase, hd, pi, HID_Report_Output );
			break;

		case 11: // Feature
			error = AddField( usbbase, hd, pi, HID_Report_Feature );
			break;

		case 10: // Collection
			if ( ( pi->ignored_depth ) || ( pi->uval >= 0x80 ) )
			{
				if ( ! pi->ignored_depth )
				{
					pi->ignored_depth = pi->level + 1;
				}

				if ( pi->level )
				{
					pi->level++;
					break;
				}
			}

			un = Header_Head( &pi->usages );

			usage = 0;

			if ( ( un ) && ( un->Max == un->Min ) )
			{
				usage = ( un->Extended & 1 ) ? un->Min : pi->gn->UsagePage | ( un->Min & 0xffff );
			}

			if ( ( ! pi->gain_depth ) && ( pi->uval == 2 ) && ( un ) &&
				( ! pi->pool_delimiter ) && ( ! pi->usageflag ) && ( ! Node_Next( un ) ) &&
				( GainUsage( pi->gn->UsagePage, un->Min, un->Extended & 1 ) == 0x000f007d ) &&
				( GainUsage( pi->gn->UsagePage, un->Max, un->Extended & 2 ) == 0x000f007d ) )
			{
				pi->gain_depth = pi->level + 1;
			}

			if ( ( pi->uval == 2 ) && ( usage == 0x000f007f ) )
			{
				if ( ! pi->pool_depth )
				{
					pi->pool_depth = pi->level + 1;
					pi->pool_collection++;
				}
				else if ( ! pi->pool_nested )
				{
					pi->pool_nested = pi->level + 1;
				}
			}

			if ( ( ! pi->pid_state_depth ) && ( pi->uval == 2 ) && ( usage == 0x000f0092 ) )
			{
				pi->pid_state_depth = pi->level + 1;
			}

			if ( ( ! pi->pid_depth ) && ( un ) && ( ( un->Min >> 16 ) == 0x0f ) )
			{
				pi->pid_depth = pi->level + 1;
			}

			if ( ! pi->level )
			{
				if ( ! un )
				{
					return ( TRUE );
				}

				pi->rn = Node_Report_Alloc( usbbase, hd );

				if ( ! pi->rn )
				{
					hd->AllocationFailed = TRUE;

					return ( TRUE );
				}

				pi->rn->UsageID = un->Min;
					pi->rn->Ignored = pi->ignored_depth != 0;
				pi->rn->Collection = ++pi->collection_count;
				pi->finger_count = 0;

				NODE_ADDTAIL( &pi->reports, pi->rn );
			}
			else if ( ( ( pi->rn->UsageID == HID_USAGE_TOUCH_SCREEN ) || ( pi->rn->UsageID == HID_USAGE_TOUCH_PAD ) ) &&
				( ! pi->finger_depth ) )
			{
				un = Header_Head( &pi->usages );

				if ( ( un ) && ( un->Min == HID_USAGE_FINGER ) )
				{
					pi->finger_depth = pi->level + 1;
					pi->finger_count++;
				}
			}

			pi->level++;
			break;

		case 12: // End Collection
			if ( ! pi->level )
			{
				return ( TRUE );
			}

			if ( pi->level == pi->ignored_depth )
			{
				pi->ignored_depth = 0;
			}

			if ( pi->level == pi->finger_depth )
			{
				pi->finger_depth = 0;
			}

			if ( pi->level == pi->pid_state_depth )
			{
				pi->pid_state_depth = 0;
			}

			if ( pi->level == pi->pid_depth )
			{
				pi->pid_depth = 0;
			}

			if ( pi->level == pi->gain_depth )
			{
				pi->gain_depth = 0;
			}

			if ( pi->level == pi->pool_depth )
			{
				pi->pool_depth = 0;
			}

			if ( pi->level == pi->pool_nested )
			{
				pi->pool_nested = 0;
			}

			if ( ! --pi->level )
			{
				pi->rn = NULL;
			}
			break;
	}

	while ( ( un = NODE_REMHEAD( &pi->usages ) ) )
	{
		Node_Usage_Free( usbbase, un );
	}

	pi->usageflag = 0;
	pi->usage_extended = 0;
	pi->pool_delimiter = FALSE;
	pi->delimiter_branch = 0;

	return ( error );
}

// --
