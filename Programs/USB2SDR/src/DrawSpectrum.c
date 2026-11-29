
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include <graphics/gfxmacros.h>
#include <graphics/rpattr.h>
#include <intuition/cghooks.h>
#include <intuition/gadgetclass.h>
#include <proto/graphics.h>
#include <stdio.h>
#include <string.h>
#include "SDRWindow.h"

// --

static const U32 HeatColors[] =
{
	0xff101a30, 0xff182b49, 0xff203e5d, 0xff195470, 0xff176b81,
	0xff168795, 0xff20a6a6, 0xff44bfa4, 0xff7fd493, 0xffbbc975,
	0xffedbb65, 0xfffda758, 0xffffbb78, 0xffffd296, 0xffffe5bb, 0xfffff4dc,
};

struct Plot
{
	struct RastPort Port;
	const struct DrawInfo *DrawInfo;
	BOOL TrueColor;
};

// --

static void
SetColor( struct Plot *plot, U32 color, U32 pen )
{
	if ( plot->TrueColor )
	{
		SetRPAttrs( &plot->Port, RPTAG_APenColor, color, TAG_END );
	}
	else
	{
		SetAPen( &plot->Port, plot->DrawInfo->dri_Pens[pen] );
	}
}

// --

static void
DrawLabel( struct Plot *plot, S32 x, S32 y, const char *label )
{
	Move( &plot->Port, x, y );

	Text( &plot->Port, label, strlen( label ) );
}

// --

static void
DrawFrequency( struct Plot *plot, S32 x, S32 y, const char *label, S32 align )
{
	S32 length;

	length = TextLength( &plot->Port, label, strlen( label ) );

	DrawLabel( plot, x - length * align / 2, y, label );
}

// --

static U32
PixelBin( const U8 *levels, U32 column, U32 width )
{
	U32 bin;
	U32 end;
	U32 peak;

	bin = column * SPECTRUM_BINS / width;
	end = ( column + 1 ) * SPECTRUM_BINS / width;
	peak = ( bin + end ) / 2;

	// Preserve narrow carriers when several FFT bins share one screen pixel.
	while( bin < end )
	{
		if ( levels[bin] > levels[peak] )
		{
			peak = bin;
		}

		bin++;
	}

	return ( peak );
}

// --

static void
DrawWaterfall( struct Plot *plot, struct SDRSpectrumView *view, S32 left, S32 top, U32 width, U32 rows )
{
	static const U8 Pens[] = { BACKGROUNDPEN, SHADOWPEN, FILLPEN, SHINEPEN };
	const U8 *levels;

	U32 y;
	U32 x;
	U32 history;
	U32 heat;
	U32 count;

	count = sizeof( HeatColors ) / sizeof( HeatColors[0] );

	for( y = 0; y < rows; y++ )
	{
		history = ( view->Head + SPECTRUM_ROWS - y ) % SPECTRUM_ROWS;
		levels = ( y < view->Count ) ? view->History[history] : NULL;

		for( x = 0; x < width; x++ )
		{
			heat = levels ? levels[PixelBin( levels, x, width )] * ( count - 1 ) / SPECTRUM_RANGE : 0;

			if ( plot->TrueColor )
			{
				view->Pixels.RGB[y][x] = HeatColors[heat];
			}
			else
			{
				view->Pixels.Indexed[y][x] = plot->DrawInfo->dri_Pens[Pens[heat / 4]];
			}
		}
	}

	if ( plot->TrueColor )
	{
		WritePixelArray( (U8 *) view->Pixels.RGB, 0, 0, sizeof( view->Pixels.RGB[0] ), PIXF_A8R8G8B8,
			&plot->Port, left, top, width, rows );
	}
	else
	{
		WriteChunkyPixels( &plot->Port, left, top, left + width - 1, top + rows - 1,
			&view->Pixels.Indexed[0][0], sizeof( view->Pixels.Indexed[0] ) );
	}
}

// --

static void
DrawTrace( struct Plot *plot, const U8 *levels, S32 left, S32 bottom, U32 width, U32 height )
{
	U32 x;
	S32 y;

	SetColor( plot, 0xff58e6c7, SHINEPEN );

	for( x = 0; x < width; x++ )
	{
		y = bottom - levels[PixelBin( levels, x, width )] * height / SPECTRUM_RANGE;

		if ( ! x )
		{
			Move( &plot->Port, left, y );
		}
		else
		{
			Draw( &plot->Port, left + x, y );
		}
	}
}

// --

static void
DrawSpectrum( struct Gadget *gadget, const struct gpRender *render )
{
	struct SDRWindow *app;
	struct SDRSpectrumView *view;
	struct Plot plot;

	S32 x;
	S32 y;
	S32 left;
	S32 right;
	S32 top;
	S32 bottom;
	S32 fontHeight;
	S32 baseline;
	S32 waterfall;
	S32 available;
	U32 width;
	U32 height;
	U32 rows;
	U32 tick;

	app = gadget->UserData;

	if ( ( ! app ) || ( ! render->gpr_RPort ) || ( ! render->gpr_GInfo ) ||
		( gadget->Width <= 0 ) || ( gadget->Height <= 0 ) )
	{
		return;
	}

	view = &app->Spectrum;
	view->WaterfallWidth = 0;
	plot.Port = *render->gpr_RPort;
	plot.DrawInfo = render->gpr_GInfo->gi_DrInfo;
	plot.TrueColor = ( plot.Port.BitMap ) && ( GetBitMapAttr( plot.Port.BitMap, BMA_DEPTH ) > 8 );

	if ( ( ! plot.Port.Font ) || ( ( ! plot.TrueColor ) && ( ! plot.DrawInfo ) ) )
	{
		return;
	}

	SetDrMd( &plot.Port, JAM1 );

	SetDrPt( &plot.Port, 0xffff );

	SetColor( &plot, 0xff101a30, BACKGROUNDPEN );

	RectFill( &plot.Port, gadget->LeftEdge, gadget->TopEdge,
		gadget->LeftEdge + gadget->Width - 1, gadget->TopEdge + gadget->Height - 1 );

	fontHeight = plot.Port.Font->tf_YSize;
	baseline = plot.Port.Font->tf_Baseline;
	available = gadget->Height - fontHeight * 3 - 20;
	left = gadget->LeftEdge + TextLength( &plot.Port, "-80", 3 ) + 14;
	width = MIN( MAX( 0, gadget->LeftEdge + gadget->Width - left - 10 ), (S32) SPECTRUM_BINS );

	if ( ( available < 16 ) || ( width < 100 ) )
	{
		return;
	}

	right = left + width - 1;
	top = gadget->TopEdge + fontHeight + 8;
	rows = MIN( available / 3, (S32) SPECTRUM_ROWS );
	height = available - rows;
	bottom = top + height;
	waterfall = bottom + fontHeight * 2 + 7;
	view->WaterfallLeft = left - gadget->LeftEdge;
	view->WaterfallTop = waterfall - gadget->TopEdge;
	view->WaterfallWidth = width;
	view->WaterfallRows = rows;

	SetColor( &plot, 0xff314866, SHADOWPEN );

	for( tick = 0; tick <= 4; tick++ )
	{
		x = left + ( width - 1 ) * tick / 4;

		Move( &plot.Port, x, top );

		Draw( &plot.Port, x, bottom );
	}

	for( tick = 0; tick <= 2; tick++ )
	{
		y = top + height * tick / 2;

		Move( &plot.Port, left, y );

		Draw( &plot.Port, right, y );
	}

	SetColor( &plot, 0xffd3e4f4, TEXTPEN );

	DrawLabel( &plot, left, gadget->TopEdge + baseline + 4, "Live spectrum (dBFS)" );

	DrawLabel( &plot, gadget->LeftEdge + 4, top + baseline / 2, "0" );

	DrawLabel( &plot, gadget->LeftEdge + 4, top + height / 2 + baseline / 2, "-40" );

	DrawLabel( &plot, gadget->LeftEdge + 4, bottom + baseline / 2, "-80" );

	y = bottom + baseline + 4;

	DrawFrequency( &plot, left, y, view->Frequencies[0], 0 );

	if ( width >= (U32) TextLength( &plot.Port, view->Frequencies[1], strlen( view->Frequencies[1] ) ) * 3 + 12 )
	{
		DrawFrequency( &plot, left + width / 2, y, view->Frequencies[1], 1 );
	}

	DrawFrequency( &plot, right, y, view->Frequencies[2], 2 );

	DrawLabel( &plot, left, waterfall - fontHeight + baseline - 1, "Waterfall (click to tune FM)" );

	if ( view->Count )
	{
		DrawTrace( &plot, view->History[view->Head], left, bottom, width, height );
	}

	DrawWaterfall( &plot, view, left, waterfall, width, rows );
}

// --

static S32
WaterfallBin( struct Gadget *gadget, S32 x, S32 y )
{
	struct SDRWindow *app;
	struct SDRSpectrumView *view;

	U32 row;

	app = gadget->UserData;
	view = &app->Spectrum;
	x -= view->WaterfallLeft;
	y -= view->WaterfallTop;

	if ( ( x < 0 ) || ( x >= view->WaterfallWidth ) || ( y < 0 ) ||
		( y >= view->WaterfallRows ) || ( (U32) y >= view->Count ) )
	{
		return ( -1 );
	}

	row = ( view->Head + SPECTRUM_ROWS - y ) % SPECTRUM_ROWS;

	return ( PixelBin( view->History[row], x, view->WaterfallWidth ) );
}

// --

static ULONG
SpectrumDispatch( struct Hook *hook, APTR object, APTR message )
{
	Class *class;
	struct gpDomain *domain;
	struct gpHitTest *hit;
	struct gpInput *input;
	Msg msg;

	S32 bin;

	class = (Class *) hook;
	msg = message;

	switch( msg->MethodID )
	{
		case GM_DOMAIN:
		{
			domain = message;
			domain->gpd_Domain.Width = 510;
			domain->gpd_Domain.Height = 202;

			if ( domain->gpd_Which == GDOMAIN_MINIMUM )
			{
				domain->gpd_Domain.Width = 298;
				domain->gpd_Domain.Height = 150;
			}
			else if ( domain->gpd_Which == GDOMAIN_MAXIMUM )
			{
				domain->gpd_Domain.Width = 32767;
				domain->gpd_Domain.Height = 360;
			}

			return ( 1 );
		}

		case GM_RENDER:
		{
			DrawSpectrum( object, message );

			return ( 1 );
		}

		case GM_HITTEST:
		{
			hit = message;

			bin = WaterfallBin( object, hit->gpht_Mouse.X, hit->gpht_Mouse.Y );

			return ( ( bin >= 0 ) ? GMR_GADGETHIT : 0 );
		}

		case GM_GOACTIVE:
		{
			input = message;

			if ( ! input->gpi_IEvent )
			{
				return ( GMR_NOREUSE );
			}

			bin = WaterfallBin( object, input->gpi_Mouse.X, input->gpi_Mouse.Y );

			if ( bin < 0 )
			{
				return ( GMR_NOREUSE );
			}

			*input->gpi_Termination = bin;

			return ( GMR_NOREUSE | GMR_VERIFY );
		}
	}

	return ( IDoSuperMethodA( class, object, msg ) );
}

// --

Object *
SDR_NewSpectrumGadget( struct SDRWindow *app )
{
	app->SpectrumClass = MakeClass( NULL, GADGETCLASS, NULL, 0, 0 );

	if ( ! app->SpectrumClass )
	{
		return ( NULL );
	}

	app->SpectrumClass->cl_Dispatcher.h_Entry = SpectrumDispatch;

	return ( NewObject( app->SpectrumClass, NULL, GA_ID, GADGET_SPECTRUM, GA_RelVerify, TRUE,
		GA_UserData, app, TAG_END ) );
}

// --

void
SDR_ResetSpectrum( struct SDRWindow *app, U32 frequency, U32 sampleRate )
{
	U32 index;
	U32 hz;

	app->Spectrum.Serial = 0;
	app->Spectrum.Head = 0;
	app->Spectrum.Count = 0;
	app->Spectrum.Frequency = frequency;
	app->Spectrum.SampleRate = sampleRate;
	hz = frequency - sampleRate / 2;

	for( index = 0; index < 3; index++ )
	{
		snprintf( app->Spectrum.Frequencies[index], sizeof( app->Spectrum.Frequencies[index] ), "%lu.%03lu MHz",
			(unsigned long) ( hz / 1000000 ), (unsigned long) ( hz % 1000000 / 1000 ) );

		hz += sampleRate / 2;
	}

	if ( app->Window )
	{
		RefreshGList( (PTR) app->Gadgets[GADGET_SPECTRUM], app->Window, NULL, 1 );
	}
}

// --

void
SDR_CollectSpectrum( struct SDRWindow *app )
{
	struct SDRSpectrumView *view;
	struct SDRCaptureJob *job;

	BOOL redraw;

	view = &app->Spectrum;
	job = &app->Job;

	ObtainSemaphore( &job->Lock );

	redraw = ( view->Serial != job->SpectrumSerial );

	if ( redraw )
	{
		view->Serial = job->SpectrumSerial;
		view->Head = ( view->Head + 1 ) % SPECTRUM_ROWS;
		view->Count = MIN( view->Count + 1, SPECTRUM_ROWS );

		CopyMem( job->SpectrumLevels, view->History[view->Head], SPECTRUM_BINS );
	}

	ReleaseSemaphore( &job->Lock );

	if ( redraw )
	{
		RefreshGList( (PTR) app->Gadgets[GADGET_SPECTRUM], app->Window, NULL, 1 );
	}
}

// --
