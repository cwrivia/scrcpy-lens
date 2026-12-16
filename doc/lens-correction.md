# GPU lens correction

Use `--lens-correction` to correct radial distortion in a mirrored VR view.
It is disabled by default. Video playback and `--no-control` are required
because the input path has no inverse mapping for corrected touches.

## Quest 3 example

The following settings are for a particular crop of one eye. Recheck the
center and coefficients if the headset, eye, crop or angle changes.

```bash
scrcpy-lens --no-control \
  --display-id=0 \
  --crop=1792:1008:72:564 \
  --angle=20 \
  --video-codec=h264 \
  --video-bit-rate=20M \
  --max-fps=60 \
  --no-audio \
  --lens-correction \
  --lens-cx=0.53 \
  --lens-cy=0.51 \
  --lens-k1=-0.15 \
  --lens-k2=0.00 \
  --print-fps
```

| Option | Range | Default | Meaning |
| --- | --- | --- | --- |
| `--lens-cx` | 0 to 1 | 0.5 | Horizontal center from the left |
| `--lens-cy` | 0 to 1 | 0.5 | Vertical center from the top |
| `--lens-k1` | −1 to 1 | 0 | Quadratic radial coefficient |
| `--lens-k2` | −1 to 1 | 0 | Quartic radial coefficient |

The four numeric options alone do not enable correction. With both
coefficients at zero, scrcpy uses its usual texture draw. Extreme values
may cause the mapping to fold over itself.

### Optional Quest 3 adjustment

If the left sidebar bows toward the left while the right edge is nearly
straight, try replacing the four numeric options in the example with

```bash
--lens-cx=0.57 --lens-cy=0.55 --lens-k1=-0.19 --lens-k2=0.025
```

This estimate comes from a cropped screenshot of the Quest settings panel.
Keep the same crop and angle. Compare the sidebar divider and both outside
edges from the same head position. The nonzero k2 selects the denser grid.
The benchmark below uses the original example.

### Higher-quality Quest 3 preset

The HQ launcher requests 100 Mbps HEVC at up to 60 FPS over USB and
disables automatic downsizing on encoder failure. By default it opens
the standard 1920×1080 window with the HD calibration and no Mac audio.

```bash
scrcpy-lens-quest3-hq
```

For a 3840×2160 Syphon feed without a preview, run

```bash
scrcpy-lens-quest3-hq --syphon-only
```

Use `--syphon` instead for a native preview and a 1920×1080 feed.
Both Syphon modes use the same OBS sources and virtual audio device as the HD preset.
Run only one publisher at a time. Stop it with Ctrl+C. To switch back, run
`scrcpy-lens-quest3-hd --syphon-only`. Both launchers accept `--no-audio`.

Only in `--syphon-only` mode does HQ override the HD crop with
`1920:1440:8:348`. The extra 180 rows above and below keep the center at (968, 1068).
The Quest sends the unrotated image. On the Mac,
`--syphon-view=1920:1080:20:2` combines the original 20° clockwise rotation
and lens correction with 2× scaling to a 3840×2160 Syphon texture. This
preserves the original field of view and avoids resampling the rotated
image a second time. It does not give the headset a native 4K image.
The Metal shader uses bicubic luma with a local range clamp and bilinear
chroma. The scrcpy `--record` option saves the unrotated input in this mode.
Use OBS to record the corrected result.

The four view fields are width, height, clockwise integer degrees and
scale (1 or 2). The dimensions before scaling define the coordinate
system for the lens model. The view is centered in the decoded frame.
Each output dimension is limited to 4096 pixels. A smaller input may
leave black corners. This option requires `--syphon-only`.

For a 1:1 HQ recording use a 3840×2160 OBS canvas and output at 60 FPS.
An existing canvas with a different aspect ratio may add black bars.
If storage or encoder load is a concern, try 2560×1440 or the HD preset.

### 1080p Syphon output for OBS on macOS

Connect the Quest 3 and run one of the following commands before opening OBS.
Both use the HD crop and coefficients below. The second keeps a resizable preview with
standard window controls. Neither forces the preview to stay on top.

```bash
scrcpy-lens-quest3-hd --syphon-only
scrcpy-lens-quest3-hd --syphon
```

1. In OBS, add a **Syphon Client** source and select the **Scrcpy Lens**
   server. Start the publisher first so it appears in the server list.
2. Fit the source to the canvas while keeping its aspect ratio. For a 1:1
   recording use a 1920×1080 canvas and output at 60 FPS.
3. Add an **Audio Input Capture** source in the same scene and select
   **Virtual Desktop Speakers**. Keep OBS monitoring off and mute any
   existing macOS app capture for Scrcpy Lens to avoid double audio.
   Check the input meter while playing a game.
4. Keep the publisher running. Stop it with Ctrl+C in the terminal. Closing
   the preview also stops the publisher. If the server disappears after a
   restart, reselect it in the source properties.

The HD launcher adds [`--audio-dup`](audio.md) in both Syphon modes. This
keeps playback on the Quest and sends a copy to the Mac over the scrcpy
connection. Syphon carries video only. The HD preset routes game audio to
the existing **Virtual Desktop Speakers** loopback device, leaving the
system output and volume alone. Other apps listening to that virtual
device can also receive its audio. Avoid using Virtual Desktop streaming
or sending other sounds to this device during capture.

Use `--audio-output-device="Another Device"` to select another installed
loopback device and select its matching input in OBS. To play through the
system output again, append `--audio-output-device=default` and switch OBS
back to **macOS Audio Capture** for **Scrcpy Lens**. Use one source at a time.
If the named device is unavailable, scrcpy reports the missing device and
does not retry playback through the speakers.

Android 13 or newer is required for duplication and individual
apps can opt out. Append `--no-audio` for the previous video-only behavior.
Explicit audio source and playback options take precedence over the preset.
Ordinary window capture without Syphon still defaults to video only.

Both options also work on the generic `scrcpy-lens` command. Add the lens
flags there to enable correction. `--syphon-only` implies `--no-control`
and keeps an internal SDL window hidden. When playing audio without a
preview, the client registers a transparent, noninteractive macOS panel so
the application appears in OBS's audio picker. Leave video playback enabled.
Use the Metal renderer. On demand, the client loads [SyphonMetalServer][syphon]
from `/Library/Frameworks/Syphon.framework` or the copy bundled in
`/Applications/OBS.app/Contents/Frameworks`. No separate server app or
Syphon SDK is needed for this build.

The Metal pass uses the same lens mesh as the preview and publishes a BGRA
texture at the oriented decoded dimensions. Changing the window size, its
visibility or display density does not resize the source. Changing the
stream dimensions or rotating the content by 90° can resize it. VideoToolbox
NV12 planes are shared through IOSurface. Software decoding uploads planar
8-bit YUV 4:2:0. No video is read back to the CPU or encoded again by scrcpy.
The built-in `--record` path still saves the original uncorrected stream.

When no client is connected, the publisher skips rendering. With clients,
up to three submissions can be in flight. `--print-fps` reports Syphon GPU
completions, skipped submissions when busy, and mean GPU time per command
buffer. These measurements exclude OBS encoding and recording.

### 1080p window capture for OBS

Without Syphon the local `scrcpy-lens-quest3-hd` launcher uses these options.

```bash
scrcpy-lens --no-control --display-id=0 --crop=1920:1080:8:528 --angle=20 \
  --always-on-top --window-title="Quest 3 - Scrcpy Lens" \
  --video-codec=h265 --video-bit-rate=50M --max-fps=60 --no-audio \
  --lens-correction --lens-cx=0.56536 --lens-cy=0.54676 \
  --lens-k1=-0.21811224 --lens-k2=0.03294526 \
  --window-width=1920 --window-height=1080 --print-fps
```

The crop extends the adjusted view by 64 pixels on each side and 36 at
the top and bottom. Its rotation center stays at (968, 1068). The optical
center moves by (64, 36) in crop coordinates. Scaling k1 by (15/14)² and
k2 by (15/14)⁴ preserves the radial mapping in the shared region. The extra
pixels expand the field of view. Higher bitrate can help preserve detail in
motion. A 10-second USB test confirmed 1920×1080 HEVC and VideoToolbox
decoding at 59–60 FPS after startup.

The local HD launcher runs the client in `Scrcpy Lens.app` under the install
prefix with bundle ID `local.scrcpy.lens.quest3`. This extra macOS packaging
is specific to the local install. When upgrading, refresh the bundled client
and its signature as well. The launcher keeps standard macOS window controls
and floats above OBS so Stage Manager does not reduce it to a thumbnail.

Start the HD launcher before OBS. In macOS Screen Capture, use Window
Capture and select `[Scrcpy Lens] Quest 3 - Scrcpy Lens`. If the window ID
changes on restart, reselect the new window. Application Capture can also
target `Scrcpy Lens` on the display containing the window.
For a 1:1 recording, capture the window in OBS and crop out the title bar
if visible. Use 1920×1080 for both the canvas and output at 60 FPS.
For a borderless window, append `--window-borderless` at launch.

## Where correction runs

1. The client forwards capture options in `app/src/server.c`. On Android,
   `ScreenCapture.java` builds the crop, capture orientation and angle
   transforms in that order, before encoding. The resulting frame can be
   constrained by `--max-size`. A USB test recorded the same view with 0°
   and 20° at 1792×1008. Luma correlation between sampled frames rose from
   0.52 to 0.90 when aligned by 20° clockwise. Do not rotate a second time.
2. In `app/src/scrcpy.c`, the recorder receives encoded packets directly
   from the demuxer. `--record` therefore includes the capture transform
   and excludes lens correction. The decoder in `decoder.c` receives an
   AVFrame, pushes it to the sinks and releases its reference. The optional
   `video_regulator.c` and latest-frame replacement in `frame_buffer.c`
   are unchanged. The screen consumes the pending frame by moving its
   reference.
3. `sdl_hints.c` and `screen.c` select the SDL renderer. `texture.c` keeps
   the existing interop selection and color handling. On macOS, VideoToolbox
   wraps the pixel buffer as an NV12 Metal texture. Software decoding uses
   `SDL_UpdateYUVTexture` with YV12. The lens path requires a GPU renderer
   and preserves the selected `--hwdec` mode.
4. `screen.c` draws the texture using [SDL_RenderGeometry][geometry].
   `lens.c` builds an indexed 64×64 grid for the example. For |k1| > 0.25
   or nonzero k2 it uses 128×128. The grid is cached for the fixed CLI
   parameters, decoded dimensions, destination rectangle in physical pixels
   and display orientation. Resizing and fullscreen use the existing
   content rectangle. Display mirroring and rotation change vertex positions
   after correction. Icons keep the native draw path.

The CPU computes an inverse texture lookup at grid vertices. For pixel
indices (x, y) in a W×H frame, the [FFmpeg radial model][ffmpeg] is

```text
C = (floor(cx * W), floor(cy * H))
d = (x, y) - C
r2 = 4 * dot(d, d) / (W² + H²)
source = C + d * (1 + k1 * r2 + k2 * r2²)
uv = (source + 0.5) / (W, H)
```

The center follows [FFmpeg's integer pixel convention][filter]. The half
pixel converts pixel indices to texel centers. A negative k1 with k2 zero
samples closer to the center. A positive k1 samples farther away. Clipping
triangles against the unit UV square leaves invalid regions black without
stretching the border texels. The GPU interpolates UVs and samples the
original texture with linear filtering. No video readback, per-pixel CPU
filter, extra frame queue, encoder or external player is involved.

The mesh worked with both YUV paths. Custom [GPU render state][state] was
introduced in SDL 3.4, while this project targets SDL 3.2 or later. A
separate shader implementation would also need to handle renderer and YUV
interop differences. The measured mesh error and cost below favored geometry.

## Build and install on Apple Silicon

Use Xcode Command Line Tools, Homebrew and ADB. From the repository root
on v5.1, obtain the [official server][server] or use an identical local copy.
Check the hash against [the build instructions](build.md) before building.

```bash
brew install meson ninja pkgconf sdl3 ffmpeg libusb
curl -fL https://github.com/Genymobile/scrcpy/releases/download/v5.1/scrcpy-server-v5.1 -o scrcpy-server
echo '7adb82c9634e015df3b34d7eef44a2a0fde4cd2a5d302a886e438e47f15c1739  scrcpy-server' | shasum -a 256 -c - || exit 1
prefix="$HOME/.local/opt/scrcpy-lens"
meson setup build-lens --buildtype=release --prefix="$prefix" \
  -Dprebuilt_server="$PWD/scrcpy-server"
ninja -C build-lens
./run build-lens --version
meson setup build-debug --buildtype=debug -Dprebuilt_server="$PWD/scrcpy-server"
meson test -C build-debug --print-errorlogs
meson install -C build-lens
mkdir -p "$HOME/.local/bin"
cat > "$HOME/.local/bin/scrcpy-lens" <<'SH'
#!/bin/sh
prefix="$HOME/.local/opt/scrcpy-lens"
export SCRCPY_SERVER_PATH="$prefix/share/scrcpy/scrcpy-server"
export SCRCPY_ICON_DIR="$prefix/share/icons/hicolor/256x256/apps"
exec "$prefix/bin/scrcpy" "$@"
SH
chmod 755 "$HOME/.local/bin/scrcpy-lens"
export PATH="$PATH:$HOME/.local/bin"
```

Keep the PATH addition in your shell configuration if needed. The launcher
pins the server even if another scrcpy installation exports a different path.
Meson builds unit tests only in debug mode. No Android SDK is needed.

Create the local macOS app bundle and install both Quest launchers.
Repeat these steps after upgrading the client. Run them in the same shell
as the build commands above so that `prefix` is set.

```bash
app="$prefix/Scrcpy Lens.app"
mkdir -p "$app/Contents/MacOS"
install -m 644 release/scrcpy-lens-Info.plist "$app/Contents/Info.plist"
install -m 755 "$prefix/bin/scrcpy" "$app/Contents/MacOS/Scrcpy Lens"
codesign --force --sign - "$app"
codesign --verify --strict "$app"
install -m 755 release/scrcpy-lens-quest3-hd "$HOME/.local/bin/"
install -m 755 release/scrcpy-lens-quest3-hq "$HOME/.local/bin/"
```

To run without a bundle, append `--syphon-only` or
`--syphon` to the generic HD command above and omit `--always-on-top`.
For audio, replace `--no-audio` with `--audio-dup` and select your loopback
device using `--audio-output-device`.

## Syphon validation on 2026-12-16

The installed HD launcher used a USB Quest 3, VideoToolbox, Metal and the
framework bundled in OBS 33.0.1. With OBS connected to `--syphon-only`, a
second local Syphon client received 602 BGRA textures in 10.01 seconds at
1920×1080. OBS reconnected when switching between the preview and hidden
modes. In OBS, check that text is upright. The output mesh accounts for
the bottom-left origin expected by the OBS Syphon client.

A separate preview test reduced the drawable from 1920×1080 to 960×540,
hid the SDL window and showed it again. The client continued receiving
1920×1080 frames. Software decoding with a 90° display rotation produced
1080×1920. These short checks measure delivery to a local client and do
not establish the frame rate or image quality of an encoded OBS recording.

## Validation on 2026-12-15

Tested on an Apple M5 Pro with SDL 3.4.22, FFmpeg 9.1 and a USB Quest 3
running Android 14. Release builds used Apple Clang 21. The unmodified
v5.1 baseline (`3d624f8b`) averaged 59.67 FPS over nine complete seconds
with three skips in the first second.

For a matched comparison, the same instrumented Release client ran twice
per mode with the example settings, first native then corrected, then in
reverse order. Each 12-second run produced 11 full one-second reports.
Native mode omitted the five lens flags. The headset content was live and
uncontrolled. This was not a Beat Saber benchmark.

| Metric | Native draw | Corrected |
| --- | ---: | ---: |
| Mean reported FPS | 59.86 | 59.86 |
| Skips across 22 reports | 3 | 3 |
| Mean main-thread render + present | 0.169 ms | 0.484 ms |
| Process CPU seconds, user + system, both runs | 3.50 | 3.69 |
| Elapsed seconds including startup and shutdown | 27.35 | 27.36 |
| Metal command buffers sampled | 1433 | 1431 |
| Mean GPU duration | 0.341 ms | 0.439 ms |
| GPU p95 / p99 | 1.356 / 1.936 ms | 1.613 / 2.136 ms |
| GPU durations over 2 ms | 13 | 24 |

`--print-fps` counts submitted video frames and skipped pending frames.
The wall timer covers screen rendering through SDL present, including waits,
excluding texture import. It cannot measure scanout or capture-to-display
latency. CPU time came from `/usr/bin/time -l`. A separate test executable
attached Metal completion handlers to command buffers and logged
`GPUEndTime - GPUStartTime`. The installed client has no such hooks.
The mean GPU difference was +0.098 ms per buffer. These timings cover whole
command buffers, so they cannot establish a per-frame bound for correction
alone. The larger measured change was main-thread submission (+0.315 ms).
Profile geometry submission and presentation waits first if gameplay stutters.

### Image checks and limitations

A test-only program rendered a synthetic NV12 grid on Metal at 1792×1008,
with three-pixel lines every 64 pixels. It read back the synthetic render
target for comparison. The native and zero-coefficient mesh outputs matched
exactly. For the Quest example, interpolated coordinates differed from the
analytical lookup by 0.031 pixels on average and at most 0.115 pixels.

| k1, k2 | Mean absolute 8-bit error vs FFmpeg bilinear | vs analytical bilinear |
| --- | ---: | ---: |
| 0, 0 | 6.36 | 0 |
| −0.15, 0 | 6.44 | 0.24 |
| +0.15, 0 | 7.80 | 0.19 |
| −0.35, +0.20 | 6.44 | 0.06 |

FFmpeg filtered the native grayscale grid with `cx=0.53:cy=0.51` and
`i=bilinear`. Its interpolation differs even at zero coefficients. Its
black fill was 16 on this gray input, compared with RGB 0 on the display.
The directions agreed for both signs. Other resolutions, extreme coefficients
and chroma planes may show different errors.

All 14 Meson tests passed. A separate address/undefined-behavior sanitizer
run exercised 480 mesh builds including dimension and orientation changes.
USB tests covered VideoToolbox, software decoding at 1280×720, recording,
2× pixel density, resizes, mirroring, fullscreen and repeated connections.
A debug harness sent an SDL quit event (exit 0) and interrupted only the
test video socket (disconnect icon and exit 2). Some runs logged the existing
server termination warning during cleanup, also seen on the original build.

For a manual check, play the same Beat Saber song twice with the command
above, once without all five lens options and once with them. Compare the
steady-state FPS, skips, edge alignment and response to fast head turns.
Check physical USB removal and reconnection, a live source-resolution
switch and the window close button separately. Other headsets and GPU
backends remain untested.

## Uninstall

```bash
rm -f "$HOME/.local/bin/scrcpy-lens"
rm -f "$HOME/.local/bin/scrcpy-lens-quest3"
rm -f "$HOME/.local/bin/scrcpy-lens-quest3-hd"
rm -f "$HOME/.local/bin/scrcpy-lens-quest3-hq"
rm -rf "$HOME/.local/opt/scrcpy-lens"
```

Remove the `# scrcpy-lens` PATH block from `~/.zshrc` if no other tools
need it. Homebrew scrcpy and its server are independent.

## References

The [scrcpy feature request][issue] describes the use case. The
[Quest Pro workflow][quest] and [xr-multicast][xr] informed the transform
order and GPU evaluation. No third-party implementation was copied.

[issue]: https://github.com/Genymobile/scrcpy/issues/649
[quest]: https://github.com/SimpleDevs-AR-VR/Meta-Quest-Pro-LensCorrection
[xr]: https://github.com/smitdylan2001/xr-multicast
[ffmpeg]: https://ffmpeg.org/ffmpeg-filters.html#lenscorrection
[filter]: https://ffmpeg.org/doxygen/trunk/vf__lenscorrection_8c_source.html
[geometry]: https://wiki.libsdl.org/SDL3/SDL_RenderGeometry
[state]: https://wiki.libsdl.org/SDL3/SDL_CreateGPURenderState
[server]: https://github.com/Genymobile/scrcpy/releases/download/v5.1/scrcpy-server-v5.1
[syphon]: https://github.com/Syphon/Syphon-Framework/blob/master/SyphonMetalServer.h
