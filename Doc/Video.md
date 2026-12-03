# USB Video (Experimental)

The stack registers `usb2video.device` at startup. Applications can open
`USB2_MEDIA_QUERY_UNIT` and issue `NSCMD_DEVICEQUERY` without a camera.
The Video class driver matches USB Video Class (UVC) VideoStreaming
interfaces (class `0x0E`, subclass `0x02`) and adds capture units when
compatible cameras attach. It supports MJPEG, YUY2, NV12, and generic
frame-based H.264 over bulk and isochronous IN. Preview and AVI recording
support MJPEG and YUY2. The driver prefers MJPEG when the camera offers
it and tries the camera's advertised default frame and interval first.
Applications can use `VIDEO_CMD_GET_MODE` to enumerate the camera's supported
capture settings and `VIDEO_CMD_SET_MODE` to request one while capture is stopped.
`VIDEO_CMD_QUERY` reports the negotiated format and interval, and `CMD_READ`
captures one frame. Use `VIDEO_CMD_STOP` to discard buffered packets when
pausing capture.

### Application interface

Use `SDK/include/devices/usb2video.h` from the archive and install the
matching stack and class driver. `VIDEO_CMD_GET_MODE` lists descriptor
candidates. Use `VIDEO_CMD_QUERY` after mode selection to get the
negotiated buffer size and interval. A frame-based H.264 candidate has
no frame size until Probe supplies one. NV12 frames carry the Y plane
followed by interleaved Cb/Cr at half horizontal and vertical
resolution. An H.264 read returns one encoded frame and can depend on
earlier frames or parameter sets.

`VIDEO_CMD_SET_INTERVAL` requests an interval in 100 ns units in
`io_Offset` while capture is stopped. Read back the negotiated interval
with `VIDEO_CMD_QUERY`. `VIDEO_CMD_GET_FRAME_INFO` returns the metadata
for the last successful read. Check the flags before using the PTS,
SCR, or 11-bit USB frame number. The clock frequency is in Hz and can
be zero when unavailable. The same command reports the selected color
and interlace fields before capture starts.

`VIDEO_CMD_VC_CONTROL` takes a `VideoControlRequest` with the entity
ID, control selector, UVC request code, and expected payload length.
Entity zero addresses the owning VideoControl interface. The command
supports synchronous SET and GET requests while capture is running.
The caller supplies the wire-format payload. On a control stall
`RequestError` contains the device's request error when available.
`VIDEO_CMD_READ_STATUS` waits for one validated VideoControl status
packet, including supported control changes, button events, and stream
errors. Submit it with `SendIO` and reserve a 255-byte output buffer.
Cancel an outstanding request with `AbortIO` and reap it with `WaitIO`.
The command returns `IOERR_NOCMD` for controls that require asynchronous
device SET completion.

`VIDEO_CMD_PREPARE_STILL` negotiates a limited UVC Method 2 workflow
while idle in MJPEG, YUY2, or NV12 mode. The camera must advertise a
still pattern matching the selected dimensions and return STI on the
existing video pipe.
It requires the still payload size to match the video payload and the
still image to fit the negotiated frame buffer. After at least one frame has arrived, submit a video read and use
`VIDEO_CMD_TRIGGER_STILL` to request one still image. Its reply reports
the transfer outcome. Keep reading until a still frame arrives. Check
`VIDEO_FRAME_STILL` in the metadata for the resulting frame. A camera
using Method 1 can deliver a button event through `VIDEO_CMD_READ_STATUS`
and the application can save the next regular frame. Method 3's
dedicated still endpoint remains pending.

`VIDEO_CMD_GET_STREAM_ERROR` returns the last stream error reported by
the camera. On a device format change, the active read returns
`VIDEO_ERR_FORMAT_CHANGED`. `VIDEO_CMD_GET_FORMAT_CHANGE` retrieves the
device's proposed indices, interval, and sizes when the Probe read
succeeds. Select and query a mode again before restarting capture.

The Sony PlayStation Eye (`1415:2000`) uses `misc_PlayStationEye.Class`
with the same video driver. Its OV534/OV772x capture path offers bulk YUY2
at 640 × 480 and 320 × 240, with 640 × 480 at 30 fps as the default.

## Build and install

```sh
make -C Drivers/Video
make -C Drivers/Video/Test
```

Install the matching USB2 stack, then copy `Drivers/Video/bin/cls_Video.Driver`
and `Drivers/Video/cls_Video.Class` to `Libs:USB2` on AmigaOS 4. Install
`Drivers/Video/misc_PlayStationEye.Class` there for the PlayStation Eye.
Reboot to load the class rules. Run `USB2VideoTest` to open the settings window
with **Video Capture**, **Audio Capture**, and **Audio Output** groups.
Video Capture is checked when a camera is available. If multiple video units
are available, use the **Camera** selector to update the modes and default
audio input in the same window. A camera with one format still shows that
format as an active cycle choice.
From a Shell, use `USB2VideoTest CAMERAS` to list available video units and
`USB2VideoTest UNIT 1` to select unit 1 at launch.
An open video unit stays reserved while its camera is disconnected. The driver
matches a returning camera by vendor, product, streaming interface, and USB
serial number. Cameras without a serial number must return to the same
controller and port path. Pending reads fail with a detach error. After
reconnection the same open handle can query the mode and start a new capture.
USB2VideoTest keeps the preview window open and checks for the camera once
a second. It matches the previous format, dimensions, and interval
against the returning camera's modes and shows the negotiated result. A disconnect ends and finalizes the current AVI recording.
The tool publishes the recording when the preview window closes.
The distribution archive places the tool in `Tools/`. Click **Start** to
hide settings and start the checked groups. With Video Capture unchecked,
an audio session window opens and the camera stream stays idle. Close the
session window to stop and show the same settings window with your
selections and its original position. The video
preview passes MJPEG frames from memory to the installed JPEG datatype and
converts YUY2 frames to RGB for display.

The preview is centered in a 640 × 480 area when the screen has room.
The ReAction settings window groups the controls under **Video Capture**,
**Audio Capture**, and **Audio Output**. Change mode to refresh the sizes
and rates for that format.
The size menu shows **Default** above a separator, then the remaining sizes
ordered by width and height. FPS choices run from lowest to highest. Changing
size refreshes the rates for that size. Mode and size changes keep the
previous values when offered and otherwise choose the closest available
values. The driver starts with the camera's default frame and interval for
the preferred format when the camera accepts them. If that probe fails,
**Default** uses the first mode negotiated successfully at attachment.

**Audio Capture** enables the input selector. Check **Audio Output** to
monitor the selected input through USB audio or AHI's configured unit 0.
The **Default rate** chooser in **Audio Output** also offers 44100 Hz and
48000 Hz when the selected USB output supports them. The selected rate
applies when monitoring starts.
**Mic Gain** sets the selected USB microphone's input gain when it exposes
a supported gain control. It shows the current level within the device's
range and applies changes when capture starts.
The capture window has a **Volume** slider for monitoring. It starts at
70% and adjusts playback without changing the WAV recording level.
Check **Save WAV** to enable the file picker and record to the selected
destination. The default is `RAM:usb2video-audio.wav`. The tool prefers a
USB audio input with the camera's vendor and product IDs.
Audio choices are detected when settings first opens and require the
[USB audio driver](Audio.md).

The video preview footer updates about once a second with average frame
timings in milliseconds. **Capture** measures read submission to completion as
observed by the preview. **Decode** includes conversion and pixel preparation,
and **Show** measures the draw call. Capture overlaps work on other frames.

Run `USB2VideoTest TRACE` for additional timing and shutdown details on the
serial debug output.

For video recording, check **Save AVI** in the **Video Capture** group and
choose a destination with its file picker. The default is
`RAM:usb2video.avi`. The AVI contains the captured MJPEG or YUY2 frames.
Playback uses the average captured frame rate when the timer is available.
When **Save WAV** is also checked, audio goes to a separate WAV. The tool
publishes the files when you close the session window. AVI capture continues
if only the preview decoder fails. AVI recording stops at the 2 GiB limit. If the
requested filename is occupied or publication fails, the tool keeps the
finalized recording separately and displays its path.

Live video, recording and monitoring can share an EHCI controller when the
streams fit within its [periodic schedule](EHCI.md).
The preview retries briefly when the controller cannot schedule a video
transfer. If the retries fail, the window reports insufficient USB bandwidth
and keeps the active audio session running.
Monitoring buffers enough samples for three writes before playback starts on a
USB audio device with a three-write queue. Other outputs buffer two blocks. Monitoring
keeps playing queued writes after a short write and refills the buffer when
the queue runs dry. USB playback carries leftover resampled samples into the
next 32 ms write so block boundaries follow the USB packet cadence.
Monitoring inserts silence for a reported whole USB input batch gap. When
no gap duration is available, it fills the unused part of a short input block
with silence. The WAV records the PCM received from the input.
`TRACE` reports USB input losses, short output writes,
underruns, and dropped monitor blocks when the audio session ends. With
`usb2audio.device` 1.10, repeated USB playback gaps or dropped monitor blocks
can trigger a monitor restart. The monitor drains submitted writes and refills
from recent audio while capture and WAV recording continue.
Recording continues if the monitoring output stops.

Run `USB2VideoTest UNIT 1 BRIGHTNESS` from a Shell to read the current
signed brightness from an idle UVC camera. This command uses
`usb2video.device` and keeps the selected video mode. The driver requires
a single brightness-capable Processing Unit on the bound stream's control
path. Applications can use `VIDEO_CMD_GET_BRIGHTNESS` with an open unit,
an `IOStdReq`, and an `S32` output buffer. A full result sets `io_Actual`
to four bytes. Use `USB2VideoTest UNIT 1 CONTRAST` to read unsigned
contrast from a single contrast-capable Processing Unit on the same
control path. `VIDEO_CMD_GET_CONTRAST` returns the value in a `U32`
buffer with the same request and idle-unit requirements.
`USB2VideoTest UNIT 1 GAIN` reads unsigned gain through
`VIDEO_CMD_GET_GAIN`, with the same `U32` output and idle-unit requirements.
`USB2VideoTest UNIT 1 SATURATION` reads unsigned saturation through
`VIDEO_CMD_GET_SATURATION` with the same requirements.
`USB2VideoTest UNIT 1 SHARPNESS` reads unsigned sharpness through
`VIDEO_CMD_GET_SHARPNESS` with the same requirements.

Run `USB2VideoTest MODES` in a Shell to list resolutions and frame rates
for the camera selected by [USB2Prefs](USB2Prefs.md), or unit 0 when the
preference is **Automatic**. Launch at a listed setting with, for example,
`USB2VideoTest MODE 4`. Use `UNIT` with either command to choose a specific
camera.
The preview title shows the measured display rate and
the negotiated camera frame rate while capture is running.
For a continuous range, the list includes the default and valid endpoints.
Use `MODE 0` to restore the default. USB2VideoTest attempts to reapply the
preview's requested setting after reconnecting.

Run `USB2VideoTest SAVE` from a Shell to capture 30 frames and save the last
one as `RAM:usbvideo.jpg`, `RAM:usbvideo.yuy2`, `RAM:usbvideo.nv12`,
or `RAM:usbvideo.h264`, depending on the selected format. The H.264
file contains a single encoded frame, which can require other frames
or parameter sets to decode.
Combine `MODE` and `SAVE` to capture in a selected mode.
The driver allows ten seconds for an active read to produce a complete
frame. A timed-out request reports zero frame bytes.
If the tool cannot open a video unit, check that `cls_Video.Driver` and the
class file for the camera are installed. Use `cls_Video.Class` for UVC or
`misc_PlayStationEye.Class` for the PlayStation Eye. Reboot if you installed
or updated the class file, then reconnect the camera if needed.

## Compatibility and validation

Isochronous capture requires the current stack. EHCI handles high-speed
isochronous transfers and full-speed transfers through a high-speed hub.
OHCI also handles full-speed isochronous transfers.
The driver discards incomplete YUY2 frames while waiting for a complete
one. The first few discarded frames are reported on the serial console
with their byte counts.
Use the updated `usb2.device` when the webcam has an Interface Association
Descriptor; older builds may not bind its VideoStreaming interface.
See the [EHCI guide](EHCI.md) for split-transfer limits. The driver
uses xHCI's continuation limits where available and accepts SuperSpeed
burst and Mult settings supported by the host controller. Bulk payloads
above 64 KiB are assembled across smaller USB requests.

Video uses three USB read buffers while capturing. For high-speed isochronous
input with a 125, 250, or 500 µs service interval, the driver uses 16 ms
batches on EHCI. Up to two can be linked in hardware and the third can wait
in the host controller's queue. Existing applications that register two buffers
continue to use two requests.
The video driver keeps unused packets from a completed batch for the next frame.
After a known gap in the USB reads, it discards the partial frame and waits for
a frame boundary.
Stopping capture releases the USB read buffers and returns the isochronous
interface to alternate setting 0. The selected mode is kept for the next start.
Mode changes probe the camera while it is idle. Capture commits the negotiated
mode before enabling streaming.

The new scheduling, payload, control, and still-image paths await hardware
validation. Earlier host tests covered UVC negotiation, bulk and
isochronous frame assembly, packet-error recovery, and abort and detach
cleanup. In earlier AmigaOne X5000/20 tests,
a `046D:0826` webcam registered as unit 0 and saved a 9,973-byte MJPEG frame
at 640 x 480 with frame interval 333333. YUY2 at the same size reported UVC
payload errors and timed out. The saved JPEG opened successfully, but its
first captured image was nearly black. After increasing the isochronous
read size from 16 to 256 packets on this camera, a later run completed at
least three MJPEG frames (35,225, 49,583, and 49,906 bytes). The saved
55,714-byte JPEG from that run decoded as a clear 640 x 480 image.

On the same Amiga, the preview reached the camera's 30 fps limit at 320 x 240
after the EHCI periodic scheduling update. The previous build displayed
13–16 fps at the same resolution. With webcam audio monitored through a
full-speed USB output, a later test displayed about 24–25 fps and played
audible webcam audio with some static. The C-Media `0D8C:0014` output
reported far fewer short writes at 44100 Hz than at 48000 Hz. A few
single-packet misses remained at 44100 Hz.
