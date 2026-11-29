/* SPDX-License-Identifier: GPL-3.0-or-later */

#ifndef USB2_SDR_WINDOW_H
#define USB2_SDR_WINDOW_H

#include <devices/usb2sdr.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/intuition.h>
#include <proto/usb2.h>
#include "Spectrum.h"

// --

#define RECEIVER_LIMIT 24
#define PRESET_LIMIT 32
#define PATH_SIZE 1024
#define MAX_SECONDS 86400
#define PROGRESS_INTERVAL 1048576U

enum SDRClass
{
	CLASS_WINDOW,
	CLASS_LAYOUT,
	CLASS_BUTTON,
	CLASS_CHOOSER,
	CLASS_INTEGER,
	CLASS_LABEL,
	CLASS_STRING,
	CLASS_COUNT
};

enum SDRGadget
{
	GADGET_RECEIVER,
	GADGET_FREQUENCY,
	GADGET_RATE,
	GADGET_GAIN,
	GADGET_BANDWIDTH,
	GADGET_PPM,
	GADGET_VOLUME,
	GADGET_DURATION,
	GADGET_PATH,
	GADGET_REFRESH,
	GADGET_START,
	GADGET_LISTEN,
	GADGET_SCAN,
	GADGET_NEXT,
	GADGET_PRESETS,
	GADGET_SAVE_PRESET,
	GADGET_STOP,
	GADGET_SPECTRUM,
	GADGET_STATUS,
	GADGET_COUNT
};

enum SDRMode
{
	SDR_MODE_CAPTURE,
	SDR_MODE_LISTEN,
	SDR_MODE_SCAN,
	SDR_MODE_SEEK
};

struct SDRCaptureJob
{
	struct DeathMessage Death;
	struct SignalSemaphore Lock;
	struct Task *Worker;
	struct Task *Owner;
	struct SDRTuning Tuning;
	struct SDRSpectrumAnalyzer Analyzer;
	USB2_ID InterfaceID;
	U64 Target;
	U64 Bytes;
	U64 NextSpectrum;
	U32 SpectrumSerial;
	U8 SpectrumLevels[SPECTRUM_BINS];
	U32 ProgressSignal;
	U32 ScanFrequency;
	U32 FoundFrequency;
	U32 RepeatedBytes;
	STR Path;
	BPTR File;
	const char *Failure;
	char ErrorText[96];
	S32 Result;
	S32 VolumeDB;
	BOOL Cancelled;
	enum SDRMode Mode;
};

struct SDRSpectrumView
{
	U8 History[SPECTRUM_ROWS][SPECTRUM_BINS];
	union
	{
		U32 RGB[SPECTRUM_ROWS][SPECTRUM_BINS];
		U8 Indexed[SPECTRUM_ROWS][SPECTRUM_BINS];
	} Pixels;
	U32 Serial;
	U32 Head;
	U32 Count;
	U32 Frequency;
	U32 SampleRate;
	S32 WaterfallLeft;
	S32 WaterfallTop;
	S32 WaterfallWidth;
	S32 WaterfallRows;
	char Frequencies[3][24];
};

struct SDRWindow
{
	struct ClassLibrary *Bases[CLASS_COUNT];
	struct IClass *Classes[CLASS_COUNT];
	struct Window *Window;
	struct MsgPort *Reply;
	Object *Main;
	Object *Gadgets[GADGET_COUNT];
	struct SDRCaptureJob Job;
	struct SDRSpectrumView Spectrum;
	struct IClass *SpectrumClass;
	USB2_ID Receivers[RECEIVER_LIMIT];
	char ReceiverText[RECEIVER_LIMIT][64];
	STRPTR ReceiverLabels[RECEIVER_LIMIT + 1];
	U32 Presets[PRESET_LIMIT];
	char PresetText[PRESET_LIMIT][24];
	STRPTR PresetLabels[PRESET_LIMIT + 2];
	char Path[PATH_SIZE];
	char Status[2][160];
	U32 ReceiverCount;
	U32 PresetCount;
	U32 StatusIndex;
	U32 RetuneFrequency;
	BOOL Active;
	BOOL Closing;
	BOOL StopRequested;
	BOOL SeekPending;
};

BOOL SDR_OpenWindow( struct SDRWindow *app );
void SDR_HandleWindow( struct SDRWindow *app );
void SDR_UpdateControls( struct SDRWindow *app );
void SDR_Status( struct SDRWindow *app, const char *text );
void SDR_UpdateCapture( struct SDRWindow *app, BOOL finished );
BOOL SDR_StartCapture( struct SDRCaptureJob *job, struct MsgPort *reply );
void SDR_StopCapture( struct SDRCaptureJob *job );
S32 SDR_ScanFM( struct SDRCaptureJob *job, struct USB2_Register *reg, U8 endpoint );
void SDR_SelectFM( struct SDRWindow *app, U32 frequency );
BOOL SDR_ContinueFM( struct SDRWindow *app );
void SDR_RequestStop( struct SDRWindow *app );
void SDR_LoadPresets( struct SDRWindow *app );
const char *SDR_SavePreset( struct SDRWindow *app, U32 frequency );
Object *SDR_NewSpectrumGadget( struct SDRWindow *app );
void SDR_ResetSpectrum( struct SDRWindow *app, U32 frequency, U32 sampleRate );
void SDR_CollectSpectrum( struct SDRWindow *app );

#endif
