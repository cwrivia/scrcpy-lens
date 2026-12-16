# Scrcpy Lens · Meta Quest 3 投屏与 OBS 录制

Scrcpy Lens 基于 [Genymobile/scrcpy v5.1](https://github.com/Genymobile/scrcpy/tree/v5.1)
开发，针对 Quest 3 单眼投屏时画面边缘弯曲、OBS 窗口采集受窗口大小影响，
以及录制时 Mac 重复播放头显声音的问题做了改进。项目沿用
[Apache 2.0 许可证](LICENSE)，由本仓库独立维护。

## 主要改进

- **VR 畸变校正**。客户端通过 GPU 实时校正径向畸变。Quest 3 预设包含单眼裁剪、
  20° 旋转、光心和畸变系数。游戏和系统菜单中的直线更自然，无需启动 FFplay。
  头显透视重建导致的局部变形仍可能出现。
- **OBS 视频**。macOS 通过 Metal 和 Syphon 把校正后的画面直接送给 OBS。
  录制时可以隐藏预览窗口，也可以保留窗口做现场展示。调整预览大小不会改变视频源分辨率。
- **OBS 音频**。头显继续播放游戏声音，scrcpy 将另一份音频送入指定的虚拟音频设备。
  OBS 单独采集该设备，Mac 扬声器无需播放游戏声音。

## 在 macOS 上开始使用

按[编译与安装指南](doc/lens-correction.md#build-and-install-on-apple-silicon)
从本仓库构建客户端并安装两个启动脚本。使用已开启开发者模式的 Quest 3，
通过 USB 连接 Mac，在头显中允许调试，用 `adb devices` 确认设备状态为 `device`。
使用 OBS 时，请将 OBS Studio 安装到 `/Applications`，并准备一个虚拟音频回环设备。

| 用途 | 启动命令 | 视频输出 |
| --- | --- | --- |
| 现场展示 | `scrcpy-lens-quest3-hq` | 1080p 原生窗口，默认仅头显发声 |
| 展示并录制 | `scrcpy-lens-quest3-hq --syphon` | 原生窗口和 1080p Syphon |
| 仅向 OBS 输出 | `scrcpy-lens-quest3-hq --syphon-only` | 3840×2160 Syphon，无预览窗口 |
| 降低带宽占用 | `scrcpy-lens-quest3-hd --syphon-only` | 1920×1080 Syphon，无预览窗口 |

HQ 和 HD 分别请求 100 Mbps 和 50 Mbps 的 H.265 视频，帧率上限为 60 FPS。
HQ 的 4K 输出由 Mac 对 1920×1440 的单眼输入进行旋转、校正和放大得到。
使用 `--record` 会保存校正前的编码流，需要校正后的成片请用 OBS 录制。

### 在 OBS 中接收视频和音频

1. 启动带 `--syphon` 或 `--syphon-only` 的命令。在 OBS 场景中添加
   **Syphon 客户端**，选择 **[Scrcpy Lens] Scrcpy Lens**，按需要调整画布和输出分辨率。
2. Syphon 仅传输视频。在同一场景添加 **音频输入采集**，选择 **Virtual Desktop Speakers**，
   关闭该来源的音频监听。若使用其他回环设备，在启动命令后追加
   `--audio-output-device="设备名称"`，并在 OBS 中选择对应输入。
   仅需视频时追加 `--no-audio`。部分应用会限制音频采集。
3. 观察预览和音频电平，确认后在 OBS 中开始录制或直播。按 `Ctrl+C` 停止投屏。
   若重启后预览停在上一帧，打开原 Syphon 来源设置，先选空白项，再选在线的
   **Scrcpy Lens**，即可保留已有的裁剪和布局。

### 无线投屏

在可信的同一局域网内，首次连接时保留 USB 线，运行
`scrcpy-lens-quest3-hq --tcpip`，无线画面正常后即可拔线。
USB 与 Wi-Fi 同时在线时，用 `-e` 选择无线设备，用 `-d` 选择 USB 设备。
例如，已建立无线 ADB 连接后，可降低码率向 OBS 输出。

```bash
scrcpy-lens-quest3-hq -e --syphon-only --video-bit-rate=60M
```

更多细节见[镜头校正与 OBS 配置](doc/lens-correction.md)和[无线连接指南](doc/connection.md#tcpip-wireless)。

---

下方保留上游 scrcpy 的通用说明。上游发行包不包含本仓库新增的 Quest 预设和 Syphon 功能。

> [!NOTE]
> Scrcpy Lens is an independent fork of [Genymobile/scrcpy v5.1](https://github.com/Genymobile/scrcpy).
> Build this fork for [Quest lens correction, macOS Syphon video and OBS audio routing](doc/lens-correction.md).
> The original scrcpy documentation follows.

# scrcpy (v5.1)

<img src="app/data/scrcpy.svg" width="128" height="128" alt="scrcpy" align="right" />

_pronounced "**scr**een **c**o**py**"_

This application mirrors Android devices (video and audio) connected via USB or
[TCP/IP](doc/connection.md#tcpip-wireless) and allows control using the
computer's keyboard and mouse. It does not require _root_ access or an app
installed on the device. It works on _Linux_, _Windows_, and _macOS_.

[![Linux](https://img.shields.io/badge/Linux-download-orange?style=for-the-badge&logo=linux)](doc/linux.md)&nbsp;
[![Windows](https://img.shields.io/badge/Windows-download-blue?style=for-the-badge&logo=windows)](doc/windows.md)&nbsp;
[![macOS](https://img.shields.io/badge/macOS-download-brightgreen?style=for-the-badge&logo=apple)](doc/macos.md)&nbsp;

![screenshot](assets/screenshot-debian-600.jpg)

It focuses on:

 - **lightness**: native, displays only the device screen
 - **performance**: 30~120fps, depending on the device
 - **quality**: 1920×1080 or above
 - **low latency**: [35~70ms][lowlatency]
 - **low startup time**: ~1 second to display the first image
 - **non-intrusiveness**: nothing is left installed on the Android device
 - **user benefits**: no account, no ads, no internet required
 - **freedom**: free and open source software

[lowlatency]: https://github.com/Genymobile/scrcpy/pull/646

Its features include:
 - [audio forwarding](doc/audio.md) (Android 11+)
 - [recording](doc/recording.md)
 - [virtual display](doc/virtual-display.md)
 - mirroring with [Android device screen off](doc/device.md#turn-screen-off)
 - [copy-paste](doc/control.md#copy-paste) in both directions
 - [configurable quality](doc/video.md)
 - [camera mirroring](doc/camera.md) (Android 12+)
 - [mirroring as a webcam (V4L2)](doc/v4l2.md) (Linux-only)
 - physical [keyboard][hid-keyboard] and [mouse][hid-mouse] simulation (HID)
 - [gamepad](doc/gamepad.md) support
 - [OTG mode](doc/otg.md)
 - and more…

[hid-keyboard]: doc/keyboard.md#physical-keyboard-simulation
[hid-mouse]: doc/mouse.md#physical-mouse-simulation

## Prerequisites

The Android device requires at least API 21 (Android 5.0).

[Audio forwarding](doc/audio.md) is supported for API >= 30 (Android 11+).

Make sure you [enabled USB debugging][enable-adb] on your device(s).

[enable-adb]: https://developer.android.com/studio/debug/dev-options#enable

On some devices (especially Xiaomi), you might get the following error:

```
Injecting input events requires the caller (or the source of the instrumentation, if any) to have the INJECT_EVENTS permission.
```

In that case, you need to enable [an additional option][control] `USB debugging
(Security Settings)` (this is an item different from `USB debugging`) to control
it using a keyboard and mouse. Rebooting the device is necessary once this
option is set.

[control]: https://github.com/Genymobile/scrcpy/issues/70#issuecomment-373286323

Note that USB debugging is not required to run scrcpy in [OTG mode](doc/otg.md).


## Get the app

 - [Linux](doc/linux.md)
 - [Windows](doc/windows.md) (read [how to run](doc/windows.md#run))
 - [macOS](doc/macos.md)


## Must-know tips

 - [Reducing resolution](doc/video.md#size) may greatly improve performance
   (`scrcpy -m1024`)
 - [_Right-click_](doc/mouse.md#mouse-bindings) triggers `BACK`
 - [_Middle-click_](doc/mouse.md#mouse-bindings) triggers `HOME`
 - <kbd>Alt</kbd>+<kbd>f</kbd> toggles [fullscreen](doc/window.md#fullscreen)
 - There are many other [shortcuts](doc/shortcuts.md)


## Usage examples

There are a lot of options, [documented](#user-documentation) in separate pages.
Here are just some common examples.

 - Capture the screen in H.265 (better quality), limit the size to 1920, limit
   the frame rate to 60fps, disable audio, and control the device by simulating
   a physical keyboard:

    ```bash
    scrcpy --video-codec=h265 --max-size=1920 --max-fps=60 --no-audio --keyboard=uhid
    scrcpy --video-codec=h265 -m1920 --max-fps=60 --no-audio -K  # short version
    ```

 - Start VLC in a new virtual display (separate from the device display):

    ```bash
    scrcpy --new-display=1920x1080 --start-app=org.videolan.vlc
    ```

 - Start VLC in a new _flex_ display using H.265 with a bitrate of 16 Mbps,
   while keeping the display active so it does not turn off:

    ```bash
    scrcpy --new-display -x --keep-active --start-app=org.videolan.vlc --video-codec=h265 -b16M
    ```

 - Record the device camera in H.265 at 1920x1080 (and microphone) to an MP4
   file:

    ```bash
    scrcpy --video-source=camera --video-codec=h265 --camera-size=1920x1080 --record=file.mp4
    ```

 - Capture the device front camera and expose it as a webcam on the computer (on
   Linux):

    ```bash
    scrcpy --video-source=camera --camera-size=1920x1080 --camera-facing=front --v4l2-sink=/dev/video2 --no-playback
    ```

 - Control the device without mirroring by simulating a physical keyboard and
   mouse (USB debugging not required):

    ```bash
    scrcpy --otg
    ```

 - Control the device using gamepads plugged into the computer:

    ```bash
    scrcpy --gamepad=uhid
    scrcpy -G  # short version
    ```

## User documentation

The application provides a lot of features and configuration options. They are
documented in the following pages:

 - [Connection](doc/connection.md)
 - [Video](doc/video.md)
 - [Audio](doc/audio.md)
 - [Control](doc/control.md)
 - [Keyboard](doc/keyboard.md)
 - [Mouse](doc/mouse.md)
 - [Gamepad](doc/gamepad.md)
 - [Device](doc/device.md)
 - [Window](doc/window.md)
 - [Recording](doc/recording.md)
 - [Virtual display](doc/virtual-display.md)
 - [Tunnels](doc/tunnels.md)
 - [OTG](doc/otg.md)
 - [Camera](doc/camera.md)
 - [Video4Linux](doc/v4l2.md)
 - [Shortcuts](doc/shortcuts.md)


## Resources

 - [FAQ](FAQ.md)
 - [Translations][wiki] (not necessarily up to date)
 - [Build instructions](doc/build.md)
 - [Developers](doc/develop.md)
 - [Verify release signatures](doc/verify-release.md)

[wiki]: https://github.com/Genymobile/scrcpy/wiki


## Articles

- [Introducing scrcpy][article-intro]
- [Scrcpy now works wirelessly][article-tcpip]
- [Scrcpy 2.0, with audio][article-scrcpy2]

[article-intro]: https://blog.rom1v.com/2018/03/introducing-scrcpy/
[article-tcpip]: https://www.genymotion.com/blog/open-source-project-scrcpy-now-works-wirelessly/
[article-scrcpy2]: https://blog.rom1v.com/2023/03/scrcpy-2-0-with-audio/

## Contact

You can open an [issue] for bug reports, feature requests or general questions.

For bug reports, please read the [FAQ](FAQ.md) first, you might find a solution
to your problem immediately.

[issue]: https://github.com/Genymobile/scrcpy/issues

You can also use:

 - Reddit: [`r/scrcpy`](https://www.reddit.com/r/scrcpy)
 - BlueSky: [`@scrcpy.bsky.social`](https://bsky.app/profile/scrcpy.bsky.social)
 - Twitter: [`@scrcpy_app`](https://twitter.com/scrcpy_app)


## Donate

I'm [@rom1v](https://github.com/rom1v), the author and maintainer of _scrcpy_.

If you appreciate this application, you can [support my open source
work][donate]:
 - [GitHub Sponsors](https://github.com/sponsors/rom1v)
 - [Liberapay](https://liberapay.com/rom1v/)
 - [PayPal](https://paypal.me/rom2v)

[donate]: https://blog.rom1v.com/about/#support-my-open-source-work

## License

    Copyright (C) 2018 Genymobile
    Copyright (C) 2018-2026 Romain Vimont

    Licensed under the Apache License, Version 2.0 (the "License");
    you may not use this file except in compliance with the License.
    You may obtain a copy of the License at

        http://www.apache.org/licenses/LICENSE-2.0

    Unless required by applicable law or agreed to in writing, software
    distributed under the License is distributed on an "AS IS" BASIS,
    WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
    See the License for the specific language governing permissions and
    limitations under the License.
