
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"
#include <stdlib.h>

// --

static U64
Class_Key( const struct USB2_DriverClassRule *rule )
{
	return ( ( (U64) (U16) rule->Class << 32 ) | ( (U32) (U16) rule->SubClass << 16 ) | (U16) rule->Protocol );
}

// --

static int
Compare_Rules( const void *left, const void *right )
{
	const struct USB2_DriverClassRule *a;
	const struct USB2_DriverClassRule *b;

	U64 a_class;
	U64 b_class;

	a = *(const struct USB2_DriverClassRule *const *) left;
	b = *(const struct USB2_DriverClassRule *const *) right;

	a_class = Class_Key( a );

	b_class = Class_Key( b );

	if ( a_class != b_class )
	{
		return ( ( a_class < b_class ) ? -1 : 1 );
	}

	if ( a->Priority != b->Priority )
	{
		return ( ( a->Priority > b->Priority ) ? -1 : 1 );
	}

	// Snapshot order is the order of rules and device entries in the stack.
	return ( ( a > b ) - ( a < b ) );
}

// --

static const char *
Class_Field( S16 value, char text[3] )
{
	if ( value == -1 )
	{
		return ( "--" );
	}

	snprintf( text, 3, "%02X", (unsigned) (U8) value );

	return ( text );
}

// --

static S32
Add_Class_Row( struct List *list, U32 level, U32 flags, const char *label, const char *description )
{
	struct Node *row;

	row = AllocListBrowserNode( 2, LBNA_Generation, level, LBNA_Flags, flags,
		LBNA_Column, 0, LBNCA_CopyText, TRUE, LBNCA_Text, label,
		LBNA_Column, 1, LBNCA_CopyText, TRUE, LBNCA_Text, description, TAG_END );

	if ( ! row )
	{
		return ( FALSE );
	}

	AddTail( list, row );

	return ( TRUE );
}

// --

void
Build_Class_List( struct List *list )
{
	struct USB2_DriverClassRule *rules;
	const struct USB2_DriverClassRule **ordered;
	const struct USB2_DriverClassRule *rule;
	const struct USB2_DriverClassRule *group;

	const char *description;
	U32 bytes;
	U32 capacity;
	U32 count;
	U32 index;
	char class_text[3];
	char subclass_text[3];
	char protocol_text[3];
	char label[24];

	capacity = USB2_Attr_Get( 0, USB2Tag_Attr_DriverClassRules, NULL, 0 );

	if ( ! capacity )
	{
		Add_Class_Row( list, 1, LBFLG_READONLY, "", "No driver class rules available" );

		return;
	}

	rules = AllocVecTags( capacity, TAG_END );

	if ( ! rules )
	{
		Add_Class_Row( list, 1, LBFLG_READONLY, "", "Could not read the driver class rules" );

		return;
	}

	bytes = USB2_Attr_Get( 0, USB2Tag_Attr_DriverClassRules, rules, capacity );

	count = MIN( bytes, capacity ) / sizeof( *rules );

	if ( ! count )
	{
		FreeVec( rules );

		Add_Class_Row( list, 1, LBFLG_READONLY, "", "No driver class rules available" );

		return;
	}

	ordered = AllocVecTags( count * sizeof( *ordered ), TAG_END );

	if ( ! ordered )
	{
		FreeVec( rules );

		Add_Class_Row( list, 1, LBFLG_READONLY, "", "Could not sort the driver class rules" );

		return;
	}

	for ( index = 0; index < count; index++ )
	{
		ordered[index] = &rules[index];
	}

	qsort( ordered, count, sizeof( *ordered ), Compare_Rules );

	group = NULL;

	for ( index = 0; index < count; index++ )
	{
		rule = ordered[index];

		if ( ( ! group ) || ( Class_Key( group ) != Class_Key( rule ) ) )
		{
			description = ( rule->Class == -1 ) ? "Any class" :
				GetClassName( rule->Class, rule->SubClass, rule->Protocol );

			snprintf( label, sizeof( label ), "%s - %s - %s", Class_Field( rule->Class, class_text ),
				Class_Field( rule->SubClass, subclass_text ), Class_Field( rule->Protocol, protocol_text ) );

			if ( ! Add_Class_Row( list, 1, LBFLG_HASCHILDREN, label, description ) )
			{
				break;
			}

			group = rule;
		}

		description = rule->Title[0] ? rule->Title : "Untitled driver";

		if ( ( rule->VendorID ) || ( rule->ProductID ) )
		{
			snprintf( label, sizeof( label ), "%3d %04X:%04X", (int) rule->Priority,
				(unsigned) rule->VendorID, (unsigned) rule->ProductID );
		}
		else
		{
			snprintf( label, sizeof( label ), "%3d ----:----", (int) rule->Priority );
		}

		if ( ! Add_Class_Row( list, 2, LBFLG_HIDDEN, label, description ) )
		{
			break;
		}
	}

	FreeVec( ordered );

	FreeVec( rules );
}

// --
