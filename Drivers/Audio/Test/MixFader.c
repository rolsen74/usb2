
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include <devices/inputevent.h>
#include <graphics/rpattr.h>
#include <intuition/gadgetclass.h>
#include <intuition/screens.h>
#include <proto/graphics.h>
#include <proto/intuition.h>
#include <stdio.h>
#include <string.h>
#include "MixTest.h"
#include "MixFader.h"

// --

#define FADER_MIN_WIDTH 66
#define FADER_MIN_HEIGHT 170
#define FADER_TOP 23
#define FADER_TITLE_HEIGHT 18
#define FADER_FOOT 32
#define FADER_KNOB_HEIGHT 13

struct MixFader
{
	const char *Title;
	struct BitMap *Buffer;
	const struct BitMap *ScreenBitmap;
	LONG BufferWidth;
	LONG BufferHeight;
	LONG TitlePen;
	U32 Level;
	U32 Peak;
	U32 Original;
	LONG Grab;
	ULONG Action;
	BOOL Muted;
};

struct FaderPaint
{
	struct RastPort Port;
	const struct DrawInfo *Info;
	BOOL TrueColor;
};

// --

static void
FaderColor( struct FaderPaint *paint, U32 rgb, U32 pen )
{
	if ( paint->TrueColor )
	{
		SetRPAttrs( &paint->Port, RPTAG_APenColor, rgb, TAG_END );
	}
	else
	{
		SetAPen( &paint->Port, paint->Info->dri_Pens[pen] );
	}
}

// --

static void
FaderLabel( struct FaderPaint *paint, LONG left, LONG right, LONG baseline, const char *label )
{
	ULONG length;
	LONG width;

	length = strlen( label );
	width = TextLength( &paint->Port, label, length );

	if ( width > right - left )
	{
		return;
	}

	Move( &paint->Port, ( left + right - width ) / 2, baseline );

	Text( &paint->Port, label, length );
}

// --

static LONG
FaderTop( const struct MixFader *fader )
{
	return ( FADER_TOP + ( fader->Title ? FADER_TITLE_HEIGHT : 0 ) );
}

// --

static LONG
FaderTravel( const struct Gadget *gadget, LONG top )
{
	return ( MAX( 1, gadget->Height - top - FADER_FOOT ) );
}

// --

static void
FaderKnob( struct FaderPaint *paint, LONG left, LONG top, BOOL disabled )
{
	LONG right;
	LONG bottom;

	right = left + 23;
	bottom = top + FADER_KNOB_HEIGHT - 1;

	FaderColor( paint, 0xff0a131a, SHADOWPEN );

	RectFill( &paint->Port, left + 2, top + 1, right - 1, bottom + 2 );

	RectFill( &paint->Port, left + 1, top + 2, right, bottom );

	FaderColor( paint, disabled ? 0xff57636a : 0xffd5e0e4, disabled ? SHADOWPEN : SHINEPEN );

	RectFill( &paint->Port, left + 3, top, right - 4, top );

	RectFill( &paint->Port, left + 2, top + 1, right - 3, top + 2 );

	FaderColor( paint, disabled ? 0xff4a565e : 0xff9aaab4, disabled ? SHADOWPEN : FILLPEN );

	RectFill( &paint->Port, left + 2, top + 3, right - 3, top + 5 );

	FaderColor( paint, disabled ? 0xff3f4b52 : 0xff71838e, disabled ? SHADOWPEN : FILLPEN );

	RectFill( &paint->Port, left + 2, top + 6, right - 3, top + 9 );

	FaderColor( paint, disabled ? 0xff354047 : 0xff4d5f6b, SHADOWPEN );

	RectFill( &paint->Port, left + 3, top + 10, right - 4, bottom );

	FaderColor( paint, disabled ? 0xff6a767b : 0xffe6f4f8, disabled ? SHADOWPEN : SHINEPEN );

	RectFill( &paint->Port, left + 5, top + FADER_KNOB_HEIGHT / 2,
		right - 6, top + FADER_KNOB_HEIGHT / 2 );
}

// --

static void
FaderReadout( struct FaderPaint *paint, LONG center, LONG top, U32 level, BOOL disabled )
{
	static const U8 glyphs[11][7] = {
		{ 6, 9, 9, 9, 9, 9, 6 }, { 2, 6, 2, 2, 2, 2, 7 },
		{ 6, 9, 1, 2, 4, 8, 15 }, { 14, 1, 1, 6, 1, 1, 14 },
		{ 2, 6, 10, 10, 15, 2, 2 }, { 15, 8, 8, 14, 1, 1, 14 },
		{ 6, 8, 8, 14, 9, 9, 6 }, { 15, 1, 2, 2, 4, 4, 4 },
		{ 6, 9, 9, 6, 9, 9, 6 }, { 6, 9, 9, 7, 1, 1, 6 },
		{ 9, 10, 2, 4, 4, 5, 9 }
	};

	const char *digit;
	const U8 *glyph;
	char number[5];
	LONG x;
	U32 row;
	U32 column;

	FaderColor( paint, 0xff405360, SHADOWPEN );

	RectFill( &paint->Port, center - 16, top + 1, center + 16, top + 13 );

	FaderColor( paint, 0xff0d1820, BACKGROUNDPEN );

	RectFill( &paint->Port, center - 15, top + 2, center + 15, top + 12 );

	snprintf( number, sizeof( number ), "%lu%%", (unsigned long) MIN( level, 100 ) );

	x = center - (LONG) ( strlen( number ) * 5 - 1 ) / 2;

	FaderColor( paint, disabled ? 0xff788994 : 0xffc6edf5, disabled ? SHADOWPEN : TEXTPEN );

	for( digit = number; *digit; digit++ )
	{
		glyph = glyphs[ ( *digit == '%' ) ? 10 : *digit - '0' ];

		for( row = 0; row < 7; row++ )
		{
			for( column = 0; column < 4; column++ )
			{
				if ( glyph[row] & ( 8U >> column ) )
				{
					WritePixel( &paint->Port, x + column, top + 4 + row );
				}
			}
		}

		x += 5;
	}
}

// --

static void
FaderDraw( const struct Gadget *gadget, const struct MixFader *fader, const struct RastPort *port,
	const struct DrawInfo *info, LONG left, LONG top )
{
	static const U32 steps[] = { 130, 260, 520, 1036, 2068, 4125, 6540, 10362, 16423, 23198, 29205, 32767 };

	struct FaderPaint paint;

	LONG right;
	LONG bottom;
	LONG center;
	LONG rail;
	LONG travel;
	LONG trackTop;
	LONG knob;
	LONG y;
	LONG step;
	U32 index;
	BOOL disabled;
	BOOL lit;

	paint.Port = *port;
	paint.Info = info;
	paint.TrueColor = GetBitMapAttr( paint.Port.BitMap, BMA_DEPTH ) > 8;

	disabled = !! ( gadget->Flags & GFLG_DISABLED );
	right = left + gadget->Width - 1;
	bottom = top + gadget->Height - 1;
	center = ( left + right ) / 2;
	trackTop = FaderTop( fader );
	rail = top + trackTop;
	travel = FaderTravel( gadget, trackTop );
	knob = rail + travel * ( 100 - fader->Level ) / 100;

	SetDrMd( &paint.Port, JAM1 );

	FaderColor( &paint, 0xff23303a, BACKGROUNDPEN );

	RectFill( &paint.Port, left, top, right, bottom );

	if ( fader->Title )
	{
		if ( ( ! paint.TrueColor ) && ( fader->TitlePen >= 0 ) )
		{
			SetAPen( &paint.Port, fader->TitlePen );
		}
		else
		{
			FaderColor( &paint, 0xffffffff, TEXTPEN );
		}

		FaderLabel( &paint, left, right, top + MAX( 0, ( FADER_TITLE_HEIGHT - paint.Port.TxHeight ) / 2 ) +
			paint.Port.TxBaseline, fader->Title );
	}

	FaderColor( &paint, 0xff121c25, SHADOWPEN );

	RectFill( &paint.Port, center - 23, rail - 5, center - 7, bottom - FADER_FOOT + 5 );

	RectFill( &paint.Port, center + 1, rail - 5, center + 10, bottom - FADER_FOOT + 5 );

	FaderColor( &paint, 0xff425563, FILLPEN );

	RectFill( &paint.Port, center - 17, rail, center - 14, rail + travel );

	for( index = 0; index <= 4; index++ )
	{
		y = rail + index * travel / 4;

		RectFill( &paint.Port, center + 14, y, center + ( ( index & 1 ) ? 17 : 21 ), y );
	}

	step = ( travel + 1 ) / ( sizeof( steps ) / sizeof( steps[0] ) );

	for( index = 0; index < sizeof( steps ) / sizeof( steps[0] ); index++ )
	{
		lit = ( ! disabled ) && ( fader->Peak != MIXF_PEAK_UNAVAILABLE ) && ( fader->Peak >= steps[index] );
		y = rail + travel - index * step;

		FaderColor( &paint, lit ? ( index >= 10 ? 0xfff0ac51 : 0xff4dd0ab ) : 0xff2e434e,
			lit ? HIGHLIGHTTEXTPEN : SHADOWPEN );

		RectFill( &paint.Port, center + 2, y - step + 2, center + 9, y );
	}

	FaderKnob( &paint, center - 26, knob - FADER_KNOB_HEIGHT / 2, disabled );

	FaderColor( &paint, fader->Muted ? 0xff993a52 : 0xff344a5b, fader->Muted ? FILLPEN : BACKGROUNDPEN );

	RectFill( &paint.Port, left + 6, bottom - 20, right - 6, bottom - 5 );

	FaderReadout( &paint, center, rail - FADER_TOP, fader->Level, disabled );

	FaderColor( &paint, disabled ? 0xff80919d : 0xffedf4f6,
		disabled ? SHADOWPEN : fader->Muted ? FILLTEXTPEN : TEXTPEN );

	FaderLabel( &paint, left, right, bottom - 19 + paint.Port.Font->tf_Baseline, fader->Muted ? "Muted" : "Mute" );
}

// --

static void
FaderFreeBuffer( struct MixFader *fader )
{
	if ( fader->Buffer )
	{
		WaitBlit();

		FreeBitMap( fader->Buffer );

		fader->Buffer = NULL;
	}
}

// --

static void
FaderRender( const struct Gadget *gadget, struct MixFader *fader, const struct gpRender *render )
{
	struct RastPort bufferPort;
	struct RastPort *screenPort;
	const struct DrawInfo *info;

	U32 depth;

	screenPort = render->gpr_RPort;

	if ( ( ! screenPort ) || ( ! screenPort->BitMap ) || ( ! render->gpr_GInfo ) ||
		( ! render->gpr_GInfo->gi_DrInfo ) ||
		( gadget->Width < FADER_MIN_WIDTH ) || ( gadget->Height < FADER_MIN_HEIGHT ) )
	{
		return;
	}

	info = render->gpr_GInfo->gi_DrInfo;

	if ( ( fader->ScreenBitmap != screenPort->BitMap ) || ( fader->BufferWidth != gadget->Width ) ||
		( fader->BufferHeight != gadget->Height ) )
	{
		FaderFreeBuffer( fader );

		fader->ScreenBitmap = screenPort->BitMap;
		fader->BufferWidth = gadget->Width;
		fader->BufferHeight = gadget->Height;

		depth = GetBitMapAttr( screenPort->BitMap, BMA_DEPTH );

		fader->Buffer = AllocBitMap( gadget->Width, gadget->Height, depth, BMF_MINPLANES, screenPort->BitMap );
	}

	if ( fader->Buffer )
	{
		InitRastPort( &bufferPort );

		bufferPort.BitMap = fader->Buffer;

		SetFont( &bufferPort, screenPort->Font );

		// Finish any previous copy from this bitmap before drawing into it again.
		WaitBlit();

		FaderDraw( gadget, fader, &bufferPort, info, 0, 0 );

		if ( BltBitMapRastPort( fader->Buffer, 0, 0, screenPort, gadget->LeftEdge, gadget->TopEdge,
			gadget->Width, gadget->Height, 0xc0 ) )
		{
			return;
		}

		FaderFreeBuffer( fader );
	}

	FaderDraw( gadget, fader, screenPort, info, gadget->LeftEdge, gadget->TopEdge );
}

// --

static void
FaderRedraw( Object *object, struct MixFader *fader, struct GadgetInfo *info )
{
	struct gpRender render;

	if ( ! info )
	{
		return;
	}

	render.gpr_RPort = ObtainGIRPort( info );

	if ( render.gpr_RPort )
	{
		render.MethodID = GM_RENDER;
		render.gpr_GInfo = info;
		render.gpr_Redraw = GREDRAW_UPDATE;

		FaderRender( (struct Gadget *) object, fader, &render );

		ReleaseGIRPort( render.gpr_RPort );
	}
}

// --

static void
FaderSet( struct MixFader *fader, const struct opSet *set )
{
	const struct TagItem *item;

	item = set->ops_AttrList;

	while( item )
	{
		switch ( item->ti_Tag )
		{
			case TAG_DONE:
				return;

			case TAG_MORE:
				item = (const struct TagItem *) item->ti_Data;
				continue;

			case TAG_SKIP:
				item += item->ti_Data;
				break;

			case MIXF_Level:
				if ( ! fader->Action )
				{
					fader->Level = MIN( item->ti_Data, 100 );
				}
				break;

			case MIXF_Muted:
				if ( ! fader->Action )
				{
					fader->Muted = item->ti_Data != 0;
				}
				break;

			case MIXF_Peak:
				fader->Peak = item->ti_Data;
				break;

			case MIXF_Title:
				fader->Title = (const char *) item->ti_Data;
				break;

			case MIXF_TitlePen:
				fader->TitlePen = (LONG) item->ti_Data;
				break;
		}

		item++;
	}
}

// --

static BOOL
OnMute( const struct Gadget *gadget, LONG x, LONG y )
{
	return ( ( x >= 6 ) && ( x < gadget->Width - 6 ) && ( y >= gadget->Height - 21 ) && ( y < gadget->Height - 4 ) );
}

// --

static BOOL
FaderTrack( struct MixFader *fader, const struct Gadget *gadget, LONG coordinate )
{
	LONG travel;
	LONG position;
	LONG top;
	U32 percent;

	top = FaderTop( fader );
	travel = FaderTravel( gadget, top );
	position = coordinate - fader->Grab - top;
	position = MAX( 0, MIN( position, travel ) );
	percent = 100 - ( position * 100 + travel / 2 ) / travel;

	if ( percent == fader->Level )
	{
		return ( FALSE );
	}

	fader->Level = percent;

	return ( TRUE );
}

// --

static ULONG
FaderDispatch( struct Hook *hook, APTR object, APTR message )
{
	Class *class;
	Object *opened;
	struct Gadget *gadget;
	struct MixFader *fader;
	struct gpDomain *domain;
	const struct gpHitTest *hit;
	const struct gpInput *input;
	const struct opGet *get;
	Msg msg;

	ULONG result;
	LONG coordinate;
	LONG knob;
	LONG top;

	class = (Class *) hook;
	msg = message;
	gadget = object;

	if ( msg->MethodID == OM_NEW )
	{
		opened = (PTR) IDoSuperMethodA( class, object, msg );

		if ( opened )
		{
			fader = INST_DATA( class, opened );
			fader->Title = NULL;
			fader->Buffer = NULL;
			fader->ScreenBitmap = NULL;
			fader->BufferWidth = 0;
			fader->BufferHeight = 0;
			fader->TitlePen = -1;
			fader->Level = 100;
			fader->Peak = MIXF_PEAK_UNAVAILABLE;
			fader->Action = 0;
			fader->Muted = FALSE;

			FaderSet( fader, message );
		}

		return ( (ULONG) opened );
	}

	if ( msg->MethodID == GM_DOMAIN )
	{
		domain = message;
		domain->gpd_Domain.Left = 0;
		domain->gpd_Domain.Top = 0;
		domain->gpd_Domain.Width = ( domain->gpd_Which == GDOMAIN_MAXIMUM ) ? 32767 : FADER_MIN_WIDTH;
		domain->gpd_Domain.Height = ( domain->gpd_Which == GDOMAIN_MAXIMUM ) ? 320 : FADER_MIN_HEIGHT;

		return ( 1 );
	}

	fader = INST_DATA( class, object );

	switch( msg->MethodID )
	{
		case OM_DISPOSE:
			FaderFreeBuffer( fader );

			return ( IDoSuperMethodA( class, object, msg ) );

		case OM_GET:
			get = message;

			switch ( get->opg_AttrID )
			{
				case MIXF_Level: *get->opg_Storage = fader->Level; return ( TRUE );
				case MIXF_Muted: *get->opg_Storage = fader->Muted; return ( TRUE );
				case MIXF_Active: *get->opg_Storage = !! fader->Action; return ( TRUE );
			}
			break;

		case OM_SET:
			result = IDoSuperMethodA( class, object, msg );

			FaderSet( fader, message );

			return ( result );

		case GM_RENDER:
			FaderRender( gadget, fader, message );

			return ( 1 );

		case GM_HITTEST:
			hit = message;
			coordinate = hit->gpht_Mouse.Y;
			top = FaderTop( fader );

			return ( ( ! ( gadget->Flags & GFLG_DISABLED ) ) &&
				( ( coordinate >= top - 7 && coordinate <= top + FaderTravel( gadget, top ) + 7 ) ||
				  ( OnMute( gadget, hit->gpht_Mouse.X, coordinate ) ) ) ? GMR_GADGETHIT : 0 );

		case GM_GOACTIVE:
			input = message;

			if ( ( ! input->gpi_IEvent ) || ( input->gpi_IEvent->ie_Class != IECLASS_RAWMOUSE ) )
			{
				return ( GMR_NOREUSE );
			}

			if ( OnMute( gadget, input->gpi_Mouse.X, input->gpi_Mouse.Y ) )
			{
				fader->Action = MIXF_MUTE_CHANGED;
			}
			else
			{
				fader->Action = MIXF_VOLUME_CHANGED;
				fader->Original = fader->Level;
				coordinate = input->gpi_Mouse.Y;
				top = FaderTop( fader );
				knob = top + FaderTravel( gadget, top ) * ( 100 - fader->Level ) / 100;

				fader->Grab = ( coordinate >= knob - 6 && coordinate <= knob + 6 ) ? coordinate - knob : 0;

				if ( FaderTrack( fader, gadget, coordinate ) )
				{
					FaderRedraw( object, fader, input->gpi_GInfo );
				}
			}

			return ( GMR_MEACTIVE );

		case GM_HANDLEINPUT:
			input = message;

			if ( ( input->gpi_IEvent ) && ( input->gpi_IEvent->ie_Class == IECLASS_RAWKEY ) &&
				( input->gpi_IEvent->ie_Code == 0x45 ) )
			{
				return ( GMR_NOREUSE );
			}

			if ( ( ! input->gpi_IEvent ) || ( input->gpi_IEvent->ie_Class != IECLASS_RAWMOUSE ) )
			{
				return ( GMR_MEACTIVE );
			}

			if ( input->gpi_IEvent->ie_Code == MENUUP || input->gpi_IEvent->ie_Code == MENUDOWN )
			{
				return ( GMR_NOREUSE );
			}

			if ( ( fader->Action == MIXF_VOLUME_CHANGED ) && ( FaderTrack( fader, gadget, input->gpi_Mouse.Y ) ) )
			{
				FaderRedraw( object, fader, input->gpi_GInfo );
			}

			if ( input->gpi_IEvent->ie_Code == SELECTUP )
			{
				if ( fader->Action == MIXF_MUTE_CHANGED )
				{
					if ( ! OnMute( gadget, input->gpi_Mouse.X, input->gpi_Mouse.Y ) )
					{
						return ( GMR_NOREUSE );
					}

					fader->Muted = ! fader->Muted;

					FaderRedraw( object, fader, input->gpi_GInfo );
				}

				*input->gpi_Termination = fader->Action;
				fader->Action = 0;

				return ( GMR_NOREUSE | GMR_VERIFY );
			}

			return ( GMR_MEACTIVE );

		case GM_GOINACTIVE:
			if ( ( fader->Action == MIXF_VOLUME_CHANGED ) && ( fader->Level != fader->Original ) )
			{
				fader->Level = fader->Original;
				FaderRedraw( object, fader, ((struct gpGoInactive *) message)->gpgi_GInfo );
			}

			fader->Action = 0;

			return ( 0 );
	}

	return ( IDoSuperMethodA( class, object, msg ) );
}

// --

Class *
Mix_MakeFaderClass( void )
{
	Class *class;

	class = MakeClass( NULL, GADGETCLASS, NULL, sizeof( struct MixFader ), 0 );

	if ( class )
	{
		class->cl_Dispatcher.h_Entry = FaderDispatch;
	}

	return ( class );
}

// --
