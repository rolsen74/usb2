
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

	static const U16 usages[HID_PID_POOL_FIELDS] =
	{
		0x80, 0x83, 0xa9, 0xaa, 0x81, 0x82, 0x84, 0x21, 0x5a, 0x5f, 0x6b, 0x6e, 0x73, 0x74
	};
	U32 index;
	U32 position;
	U32 count;
	U32 span;
	U32 width;
	U32 last;
	U32 first;
	U32 maximum;
	U32 usage;
	U32 begin;
	U32 end;

	if ( ( pi->pool_delimiter ) ||
		( ( layout->PIDPoolCollection ) && ( layout->PIDPoolCollection != pi->pool_collection ) ) )
	{
		layout->PIDPoolAmbiguous = TRUE;

		return;
	}

	layout->PIDPoolCollection = pi->pool_collection;

	if ( ( ( pi->level != pi->pool_depth ) && ( pi->level != pi->pool_sizes_depth ) ) ||
		( ( pi->uval & 0x103 ) != 2 ) )
	{
		return;
	}

	begin = pi->pool_sizes_depth ? USB2_PID_POOL_EFFECT_SIZE : 0;
	end = pi->pool_sizes_depth ? USB2_PID_POOL_INFO_FIELD_COUNT : USB2_PID_POOL_EFFECT_SIZE;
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

		for ( index = begin; index < end; index++ )
		{
			usage = 0x000f0000 | usages[index];

			if ( ( usage < first ) || ( usage > last ) )
			{
				continue;
			}

			// HID repeats the final usage when it declares fewer usages than fields.
			if ( ( layout->PIDPoolSize[index] ) || ( width > 32 ) ||
				( ( usage == last ) && ( position + span < count ) && ( ! Node_Next( un ) ) ) )
			{
				layout->PIDPoolAmbiguousFields |= 1U << index;

				continue;
			}

			layout->PIDPoolOffset[index] = offset + ( position + ( usage - first ) ) * width;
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
AddGainField( struct HID_PIDGainField *gain, struct pintern *pi, U32 offset )
{
	struct HID_UsageNode *un;

	U32 first;
	U32 last;
	U32 width;
	U32 position;
	U32 span;
	U32 index;

	width = pi->gn->ReportSize;
	position = 0;

	if ( ( pi->pool_delimiter ) || ( pi->usageflag ) )
	{
		gain->Ambiguous = TRUE;

		return;
	}

	for ( un = Header_Head( &pi->usages ); ( un ) && ( position < pi->gn->ReportCount ); un = Node_Next( un ) )
	{
		first = un->Min;
		last = un->Max;
		span = MIN( (U64) last - first + 1, pi->gn->ReportCount - position );

		if ( ( first <= 0x000f007e ) && ( 0x000f007e - first < span ) )
		{
			index = position + 0x000f007e - first;

			if ( ( pi->level != pi->gain_depth ) || ( gain->Size ) ||
				( ( pi->uval & 0x107 ) != 2 ) || ( ! width ) || ( width > 32 ) ||
				( ( last == 0x000f007e ) && ( index + 1 < pi->gn->ReportCount ) && ( ! Node_Next( un ) ) ) ||
				( pi->gn->LogicalBounds != 3 ) || ( pi->gn->MinLogical < 0 ) ||
				( pi->gn->MaxLogical < pi->gn->MinLogical ) || ( (U64) pi->gn->MaxLogical >= ( (U64) 1 << width ) ) )
			{
				gain->Ambiguous = TRUE;

				return;
			}

			gain->Offset = offset + index * width;
			gain->Size = width;
			gain->Minimum = pi->gn->MinLogical;
			gain->Maximum = pi->gn->MaxLogical;
		}

		position += span;
	}
}

// --

SEC_CODE static void
AddStateFields( struct HID_ReportLayout *layout, struct pintern *pi, U32 offset )
{
	struct HID_UsageNode *un;

	static const U32 usages[USB2_PID_STATE_FIELD_COUNT] =
	{
		0x94, 0x9f, 0xa0, 0xa4, 0xa5, 0xa6, 0x22
	};
	U32 index;
	U32 position;
	U32 width;
	U32 span;
	U32 usage;
	U32 bit;

	if ( ( ( pi->uval & 0x107 ) != 2 ) || ( pi->pool_delimiter ) || ( pi->usageflag ) )
	{
		return;
	}

	position = 0;
	width = pi->gn->ReportSize;

	for ( un = Header_Head( &pi->usages ); ( un ) && ( position < pi->gn->ReportCount ); un = Node_Next( un ) )
	{
		span = MIN( (U64) un->Max - un->Min + 1, pi->gn->ReportCount - position );

		for ( index = 0; index < USB2_PID_STATE_FIELD_COUNT; index++ )
		{
			usage = 0x000f0000 | usages[index];

			if ( ( index == USB2_PID_STATE_EFFECT ) && ( un->Min <= 0x000f008f ) &&
				( 0x000f008f - un->Min < span ) )
			{
				if ( ( un->Min <= usage ) && ( usage - un->Min < span ) )
				{
					layout->PIDStateAmbiguous |= 1U << index;

					continue;
				}

				usage = 0x000f008f;
			}

			if ( ( usage < un->Min ) || ( usage - un->Min >= span ) )
			{
				continue;
			}

			bit = position + usage - un->Min;

			if ( ( layout->PIDStateSize[index] ) || ( width > 32 ) ||
				( ( usage == un->Max ) && ( bit + 1 < pi->gn->ReportCount ) && ( ! Node_Next( un ) ) ) )
			{
				layout->PIDStateAmbiguous |= 1U << index;
			}
			else
			{
				layout->PIDStateOffset[index] = offset + bit * width;
				layout->PIDStateSize[index] = width;
			}
		}

		position += span;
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
IsPIDReportRole( U32 usage )
{
	switch ( usage )
	{
		case 0x000f0021: // Set Effect
		case 0x000f005a: // Set Envelope
		case 0x000f005f: // Set Condition
		case 0x000f0068: // Custom Force Data
		case 0x000f006b: // Set Custom Force
		case 0x000f006e: // Set Periodic
		case 0x000f0073: // Set Constant Force
		case 0x000f0074: // Set Ramp Force
		case 0x000f0077: // Effect Operation
		case 0x000f007d: // Device Gain
		case 0x000f007f: // Pool
		case 0x000f0085: // Pool Move
		case USB2_PID_ROLE_BLOCK_LOAD:
		case 0x000f0090: // Block Free
		case 0x000f0092: // State
		case 0x000f0095: // Device Control
		case USB2_PID_ROLE_CREATE_EFFECT:
		{
			return ( TRUE );
		}
	}

	return ( FALSE );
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

	if ( ! ( pi->uval & 1 ) )
	{
		if ( ! ( layout->PIDRoleSeen & ( 1U << type ) ) )
		{
			layout->PIDRole[type] = pi->pid_role;
			layout->PIDRoleCollection[type] = pi->pid_role ? pi->pid_role_collection : 0;
			layout->PIDRoleSeen |= 1U << type;
		}
		else if ( ( layout->PIDRole[type] != pi->pid_role ) ||
			( ( pi->pid_role ) && ( layout->PIDRoleCollection[type] != pi->pid_role_collection ) ) )
		{
			layout->PIDRoleAmbiguous |= 1U << type;
		}
	}

	if ( ( type != HID_Report_Input ) && ( ! ( pi->uval & 1 ) ) )
	{
		struct HID_PIDGainField *gain;

		gain = &layout->PIDGain[type - HID_Report_Output];

		if ( gain->DataFields < 2 )
		{
			gain->DataFields = (U32) gain->DataFields + pi->gn->ReportCount == 1 ? 1 : 2;
		}
	}

	if ( pi->ignored_depth )
	{
		return ( FALSE );
	}

	if ( ( type == HID_Report_Output ) && ( pi->pid_sample_depth ) )
	{
		layout->PIDSampleDefinition = TRUE;

		return ( FALSE );
	}

	if ( ( type == HID_Report_Input ) && ( pi->pid_state_depth ) && ( ! ( pi->uval & 1 ) ) )
	{
		layout->HasPIDState = TRUE;

		AddStateFields( layout, pi, offset );
	}

	if ( ( type == HID_Report_Feature ) && ( ( pi->uval & 0x107 ) == 2 ) && ( pi->gn->ReportSize <= 8 ) )
	{
		AddTouchFeature( layout, pi, offset );
	}

	if ( ( type == HID_Report_Feature ) && ( pi->pool_depth ) && ( ! ( pi->uval & 1 ) ) )
	{
		AddPoolFields( layout, pi, offset );
	}

	if ( ( type != HID_Report_Input ) && ( pi->gain_depth ) && ( ! ( pi->uval & 1 ) ) )
	{
		AddGainField( &layout->PIDGain[type - HID_Report_Output], pi, offset );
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

			if ( ( pi->level == pi->pool_depth ) && ( pi->pool_depth ) &&
				( pi->uval == 2 ) && ( usage == 0x000f00a8 ) )
			{
				pi->pool_sizes_depth = pi->level + 1;
			}

			if ( ( ! pi->pool_depth ) && ( pi->uval == 2 ) && ( usage == 0x000f007f ) )
			{
				pi->pool_depth = pi->level + 1;
				pi->pool_collection++;
			}

			if ( ( ! pi->pid_state_depth ) && ( pi->uval == 2 ) && ( usage == 0x000f0092 ) )
			{
				pi->pid_state_depth = pi->level + 1;
			}

			if ( ( ! pi->pid_role_depth ) && ( pi->uval == 2 ) && ( un ) &&
				( ! pi->pool_delimiter ) && ( ! pi->usageflag ) &&
				( ! Node_Next( un ) ) && ( IsPIDReportRole( usage ) ) )
			{
				pi->pid_role_depth = pi->level + 1;
				pi->pid_role = usage;
				pi->pid_role_collection++;
			}

			if ( ( ! pi->pid_sample_depth ) && ( pi->uval == 2 ) && ( usage == 0x000f0066 ) )
			{
				pi->pid_sample_depth = pi->level + 1;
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

			if ( pi->level == pi->pid_role_depth )
			{
				pi->pid_role_depth = 0;
				pi->pid_role = 0;
			}

			if ( pi->level == pi->pid_sample_depth )
			{
				pi->pid_sample_depth = 0;
			}

			if ( pi->level == pi->pid_depth )
			{
				pi->pid_depth = 0;
			}

			if ( pi->level == pi->gain_depth )
			{
				pi->gain_depth = 0;
			}

			if ( pi->level == pi->pool_sizes_depth )
			{
				pi->pool_sizes_depth = 0;
			}

			if ( pi->level == pi->pool_depth )
			{
				pi->pool_depth = 0;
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
