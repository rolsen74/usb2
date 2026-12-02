# USB2 AHI Audio

`usb2.audio` is an AmigaOS 4 AHI 6 driver for mono and stereo USB
streams and Classic Bluetooth stereo playback through [`usb2audio.device`](Audio.md). The **USB2 : 16-bit stereo
playback** mode supports duplex when an input supports the AHI mixing rate.
The **USB2 : 16-bit stereo recording** mode uses a USB input by itself.
The **USB2 : 24-bit HiFi stereo playback**, **USB2 : 32-bit HiFi stereo
playback**, and **USB2 :  8-bit stereo playback** modes select native
USB formats on compatible outputs.

## Build and install

```sh
make -C Drivers/Audio/USB
make -C Drivers/Audio/AHI
make -C Drivers/Audio/Test
```

1. Install the matching USB2 stack and [USB Audio class driver](Audio.md)
   (`cls_Audio.Driver` 1.14 or later for native-format routing and fallback).
2. Copy `Drivers/Audio/AHI/bin/usb2.audio` to `DEVS:AHI/` and
   `Drivers/Audio/AHI/bin/USB2` to `DEVS:AudioModes/`. The archive includes
   `usb2/Devs/AHI/usb2.audio` and `usb2/Devs/AudioModes/USB2`.
3. Restart, then select **USB2 : 16-bit stereo playback** for **Unit 0** in
   AHI Preferences.

| Mode | Default ID |
| --- | --- |
| 16-bit stereo playback | `0x7f000001` |
| 16-bit stereo recording | `0x7f000002` |
| 24-bit HiFi stereo playback | `0x7f000003` |
| 8-bit stereo playback | `0x7f000004` |
| 32-bit HiFi stereo playback | `0x7f000005` |

To override the IDs, rebuild with `make -C Drivers/Audio/AHI MODE_ID=...`
using five consecutive free IDs and reinstall the `USB2` mode file.

## Select an output

In **USB2Prefs → Audio**, use the **Speaker - Unit 0** cycle list to choose
**Automatic** or a playback device. **Automatic** picks the first compatible
output in the driver's enumeration and can fall back to PCM16 when needed.
A selected output can fail to open if it is busy. New AHI sessions use the
saved default. Selecting a specific output also requests a live switch
when one USB2 AHI session is playing.
[Audio units](USB2Prefs.md#audio)

For native output, select the corresponding AHI mode and choose a compatible
USB device in USB2Prefs. The 24-bit HiFi mode requests packed PCM24 or
24 valid bits in a four-byte sample. The 32-bit HiFi mode requests signed
integer PCM32. The 8-bit mode requests signed PCM8 or unsigned PCM8.
If the requested USB format is unavailable, playback can use PCM16.
The driver also retries PCM16 if native playback fails during startup.
For a startup retry, an explicitly assigned unit retries on the same
output. The HiFi modes request AHI's
32-bit mixer and can accept a 16-bit mixer buffer. The 8-bit mode
reduces samples to 8 bits before packing them into PCM16. Debug output
prints the active USB bit depth and encoding and reports when it uses
the fallback.

## Use a Bluetooth speaker

1. Install the matching `usb2.kmod`, `usb2.audio`, and `USB2` audio modes
   from the USB2 archive. Copy `cls_Bluetooth.Class` and
   `cls_Bluetooth.Driver` to `LIBS:USB2/`. Install the matching Bluetooth2
   module and Prefs, add the Kicklayout entry, then reboot.
   Follow the [Bluetooth installation steps](USB2BluetoothTest.md#install-and-test).
2. Put the speaker in pairing mode. In **Bluetooth2 Prefs**, scan with the
   selected USB Bluetooth adapter, select the speaker, and click **Pair**.
   Leave the PIN blank for a speaker that uses Just Works. After pairing,
   click **Use for system audio**.
3. In **AHI Preferences**, select **USB2 : 16-bit stereo playback** on the
   AHI unit your application uses. In USB2Prefs, select the Bluetooth
   endpoint and assign it to **Speaker - Unit 0**.
4. Reopen the application's AHI session and play audio. The Classic A2DP
   link starts when the first samples are queued and closes after an idle
   period. **Clear output** in Bluetooth2 Prefs removes the route for new
   application sessions.

`USB2AudioTest LIST` shows the configured speaker as output unit 64 when
its Bluetooth adapter is ready. The endpoint accepts stereo signed 16-bit
little-endian PCM at 44.1 or 48 kHz. If the speaker rejects the selected
rate, choose the other rate in AHI Preferences and reopen the application's
audio session. Use another Bluetooth adapter for live HID or file sharing
while the speaker is playing.

## Set the frequency

The playback mode offers 8, 11.025, 12, 16, 22.05, 24, 32, 44.1, and
48 kHz in AHI Preferences. Save the rate and reopen the AHI audio session.
The driver asks the USB endpoint to use the selected rate and checks the
rate it reports. When the endpoint stays at a different rate, the driver
resamples playback and filters high frequencies before downsampling.
Debug output reports both rates. The recording-only mode lists the rates
reported by the attached inputs.

## Adjust playback volume

For live volume and capture levels, use the individual sliders on
**USB2Prefs → Audio**. Unit 0 is the default speaker, and Unit 1 is the
default microphone. Units 2–4 can remember additional devices. A slider
at 0% sends silence and 100% preserves the existing AHI gain. Playback
adjustments take effect after queued audio drains.
[Audio units and volume](USB2Prefs.md#audio)

To test, leave an AHI program playing through USB2. Move its active
unit's slider from 100% to 0% and back without closing the program.
For mic gain, start an AHI recording from the default microphone and
check that moving Unit 1 to 0% gives silence without stopping capture.

In AHI Preferences, select the unit your application uses and lower its
**Volume** slider. Save the setting and reopen the application's audio
session. The driver starts each allocation at 25% PCM amplitude. AHI can
replace that value with the unit's saved setting, including full volume
at 0 dB.

If the system AHI Prefs slider is missing or disabled, check that the selected unit uses
a USB2 playback mode. Run
`Version DEVS:AHI/usb2.audio FILE` to check the installed driver.
Output volume requires `usb2.audio` 6.9 or later. Install the driver and
mode file from the same build and restart if you replaced either file.

If changing the slider has no audible effect, compare a low setting and
mute using the same AHI Preferences test sound and USB output.
To check the saved setting, save it and rerun `USB2AudioTest AHI`
with the USB2 mode selected for **Unit 0**. Direct USB playback with
`USB2AudioTest PLAY` uses its own audio path and bypasses the AHI setting.

To test the driver directly, close other AHI clients and run
`USB2AudioTest AHI VOLUME`. To test a specific mode without changing
AHI Preferences, add `8`, `16`, `24`, or `32` after `VOLUME`.
It opens the USB2 mode by name, prints the
advertised gain range, and checks gain readback at 25% amplitude and mute.
You should hear the first tone and silence during the second. The test
leaves saved preferences untouched. With `usb2.audio` 6.10 or later, the
debug log reports the gain used by the mixer and whether each run completed
a full USB write containing nonzero PCM.

## Test playback and recovery

Play the AHI Preferences test sound on the selected USB output. From
`Drivers/Audio/Test/` or the archive's `Tools/` directory, run
`USB2AudioTest AHI` for a one-second mono tone, or
`USB2AudioTest AHI STEREO` for a tone that moves from left to right.
The utility prints the AHI write error and byte count. Listen to the USB
output to verify playback and channel routing.

The driver waits for the first silent USB write to return with transferred
samples before reporting startup success. With two write slots it keeps
a second silent batch queued while the first live batch is mixed. A normal
stop lets submitted audio finish.
After detach or a hard USB output failure, close and reopen the AHI session.

To validate a hardware configuration, test sustained playback and repeated
stop and restart. Unplug the selected output during playback, reconnect it,
and reopen the AHI session. Check playback at the endpoint's reported rate.
The modes advertise the AHI real-time flag for compatibility with unit
selection. Playback still queues USB batches. Player-hook cadence and the
audible delay after live volume changes depend on the controller path.

## Record or use duplex

Select **USB2 : 16-bit stereo recording** for **Unit 0** and run
`USB2AudioTest AHI RECORD`. Speak into the USB microphone. The test
prints the byte count and peak signal level for a one-second read.
The driver converts native USB input to stereo PCM16 for AHI and duplicates
the channel of a mono microphone. Use the native USB API to keep more than
16 capture bits. The **Input** chooser lists compatible attached mono and
stereo inputs in USB input unit order. Stop recording before changing inputs.
Reopen the AHI session to refresh the list after connecting or disconnecting
hardware. The **Input Gain** slider applies software attenuation and can
mute the recording. The driver appends silence for a reported whole USB
batch gap to the same sampler callback, up to the callback limit.
If the input detaches, cancel pending AHI reads and reopen the session
after the input returns.

For duplex, select the USB2 playback mode and choose an AHI mixing rate
supported by the selected input. The USB output can run at a different
rate. Run `USB2AudioTest AHI DUPLEX` to play a quiet
tone while recording. The test reports completion for both directions.
Check microphone gain, independent stop and restart, and detach while a
read is pending on physical hardware. Two independent USB devices can
drift during long sessions. The driver does not synchronize their clocks.

## Migrate an older installation

Remove the retired `DEVS:AHI/bluetooth2.audio` and
`DEVS:AudioModes/Bluetooth2` files. Select the USB2 mode for any AHI unit
you are switching to a USB Audio output.
