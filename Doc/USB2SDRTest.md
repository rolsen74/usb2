# USB2SDR and USB2SDRTest

## Capture from the USB2SDR window

Run `USB2SDR` from the archive's `Tools/` directory. Select an attached
receiver, enter its center frequency in Hz, and choose the sample rate,
gain, bandwidth, and clock correction. Enter the path for the raw I/Q file
and select **Start capture**. A duration of zero records until **Stop**.
The window displays the number of bytes saved and keeps a partial recording
when stopped. Choose a new or empty output file. Use **Refresh receivers**
after connecting or disconnecting a dongle.

During capture, the spectrum shows relative signal power across the tuned
band in dBFS. The waterfall shows recent spectra with the newest row at the
top and stronger signals in warmer colors. The display samples short blocks
of the I/Q stream for preview. The output file contains the original raw I/Q.
The last view remains visible after capture stops.

An exact repeating I/Q block is reported as a capture warning. Raw recording
preserves the received bytes for diagnosis. FM listening, search, and WAV
decoding stop on repetition. The receiver diagnostic prints the repeat period,
payload fingerprint, and transfer length so separate runs can be compared.

USB error `-10` means the receiver's bulk input endpoint stalled. If it
happens before any samples arrive, USB2SDR clears the stall and restarts
once. A stall after capture starts stops the recording and keeps the samples
already saved.

The GUI applies tuner settings at the start of each capture. To retune,
stop the current capture and start another with the new settings.

## Listen to FM from the USB2SDR window

Connect a USB audio output supported by `usb2audio.device`. Enter the station
frequency in Hz, for example `99500000` for 99.5 MHz, and select **Listen FM**.
The tool chooses the first compatible USB audio output and plays mono broadcast
FM from 87.5 to 108 MHz. The spectrum and waterfall continue to update.
Set **FM playback level (dB)** before starting. It defaults to −34 dB and
controls the level sent directly to the USB audio device, independently of AHI.
**Stop** ends playback. **Start capture** is the separate mode for saving raw I/Q.

Select **Find FM** while the receiver is idle to sweep 87.5–108 MHz and
score candidates on a 100 kHz grid. The search fills in the strongest likely
station it finds with the current tuner settings.
Select **Listen FM** to play it. **Stop** cancels an ongoing search.

While listening, select **Next FM** to seek upward to the next likely station.
The search wraps at 108 MHz and starts playback as soon as it finds a match.
If the full search finds no other station, playback resumes at the old
frequency. **Stop** cancels the search and leaves playback stopped.

Select **Save station** to remember the active or selected FM frequency.
The **FM presets** menu holds up to 32 frequencies and persists across
restarts. Choosing a preset during playback retunes immediately. While idle,
it fills in the frequency so you can select **Listen FM** when ready.

Click a signal in a populated waterfall row to select the nearest 100 kHz
FM frequency. During **Listen FM**, the click retunes playback. After capture
or listening has stopped, it fills in the frequency for the next run.

## Command-line tool

`USB2SDRTest` is a command-line receiver tool in the archive's `Tools/`
directory. It claims the receiver while the command runs and releases it
when the command ends.

Capture and live FM require a high-speed USB RTL2832U receiver with
vendor-class interface 0. Discovery includes `0BDA:2832`, `0BDA:2838`,
and the OEM IDs in the driver table. Tuning is implemented for the R820T
family, standard R828D, and the RTL-SDR Blog V4 and V4 Lite board profiles.
E4000, FC0012, FC0013, and FC2580 currently support probe mode only.
The wider tuner and board configurations still need hardware validation.

### Probe and select a receiver

```text
USB2SDRTest
USB2SDRTest RECEIVER 1
```

Without `RECEIVER`, the tool looks for an available matching receiver and,
for capture or listening, skips receivers that cannot run the requested mode.
`RECEIVER` selects a zero-based index among currently attached matching
interfaces, including ones already in use. The tool prints the index it tries.
Indices can change when a receiver is unplugged.

### Capture, decode, and listen

```text
USB2SDRTest CAPTURE 99500000 SECONDS 3 FILE RAM:station.iq
USB2SDRTest CAPTURE 99500000 SECONDS 3 WAV RAM:station.wav
USB2SDRTest DECODE RAM:station.iq WAV RAM:station.wav
USB2SDRTest LISTEN 99500000 OUTPUT 16
USB2SDRTest CAPTURE 145500000 RATE 2048000 STREAM FILE Work:receiver.iq
USB2SDRTest DECODE Work:fm.iq RATE 2048000 WAV Work:fm.wav
```

- `CAPTURE` tunes raw I/Q from 25 MHz to 1.7 GHz. It accepts one to five
  seconds in memory and defaults to one second. `FILE` saves headerless
  unsigned 8-bit interleaved I/Q. The default path is `RAM:usb2sdr.iq`.
- Add `STREAM` and an explicit `FILE` path to write I/Q to disk as it arrives.
  `SECONDS` sets an optional duration. Without it, Ctrl+C ends the recording
  and keeps the captured prefix.
- `WAV` and `LISTEN` tune broadcast FM from 87.5 to 108 MHz. `WAV` saves mono
  48 kHz PCM16. `DECODE` can run without a receiver and reads the raw I/Q
  file in blocks. Pass the source `RATE` when it differs from the default.
  An interrupted decode finalizes a WAV header for the audio written so far.
- `LISTEN` selects the first compatible USB audio output. `OUTPUT` selects a
  legacy unit 16–31 or native unit 48–63. It converts mono FM to the output's
  PCM format at −34 dB and uses queued writes when the installed USB audio driver
  supports them. Exit diagnostics count gaps, short writes, and dropped blocks.
- Ctrl+C stops the active operation. A cancelled in-memory capture leaves its
  destination alone. Choose a new or empty file for I/Q and WAV output.
  If a write fails, the tool attempts to restore the file to the end of the
  last complete block and reports if that restoration fails. A stopped
  recording can retain the complete blocks already written.
  A final WAV header write error is reported separately. The file retains the
  captured PCM, but its WAV header may be incomplete.

### Tuner settings

| Option | Values |
| --- | --- |
| `RATE` | 1,024,000 to 2,400,000 complex samples per second, divisible by four. Default 1,024,000. |
| `GAIN` | Tenths of a dB, 0 to 496. The tuner selects a supported step. `-1` selects automatic gain and is the default. |
| `BANDWIDTH` | Analog filter preset in Hz. `6000000`, `7000000`, or `8000000`. `0` selects the 6 MHz default. |
| `PPM` | Signed oscillator correction from −200 to 200. Default 0. |

## Use the SDR library from another application

The archive's `SDK` directory contains `lib/libusb2sdr.a` and the USB2
headers. Include `<devices/usb2sdr.h>`, link the static library, and define
`IUSB2` in the application with the `usb2.device` main interface. The tool
uses this same library.

Use `SDR_FindReceiver` to obtain a candidate interface, then claim that
interface through USB2. Get the bulk endpoint with `SDR_ReceiverEndpoint`
and the tuner address with `SDR_ProbeTuner`. Pass those results and an
`SDRTuning` to `SDR_StreamIQ` on the task that owns the claim. The synchronous
sink callback receives blocks in stream order. Each buffer is valid for the
duration of the callback. Keep the claim until capture returns, reply to any
pending USB2 notifications, then unregister it. The public header specifies
return values and cancellation behavior.

## Verify on AmigaOS

Check one- and five-second captures on both xHCI and EHCI. The raw files
should contain 2,048,000 and 10,240,000 bytes, respectively. Check live audio,
Ctrl+C, and unplugging during a read, then reopen the receiver. With two
matching dongles, verify automatic selection with the first already claimed
and verify that `RECEIVER 1` selects the second.

Check a disk recording beyond five seconds at 2,048,000 samples/s and verify
that Ctrl+C leaves complete I/Q pairs. Listen through a native PCM output and
check the exit counters after sustained playback. Verify tuning against a
known signal on each claimed tuner and board variant.

Run `python3 Drivers/SDR/Test/stream_iq.py` from the repository root with a
host C compiler to exercise ordered reads, continuous capture, and shutdown
after simulated cancellation, disconnect, stall, or short read.
