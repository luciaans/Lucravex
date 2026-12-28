<p align="center">
  <img src="docs/logo.png" width="116" alt="Lucravex logo">
</p>
<h1 align="center">Lucravex</h1>
<p align="center">
  <strong>A native Windows screen recorder and editor for product demos.</strong><br>
  Record a window, follow clicks with smooth zooms, and export an MP4 or GIF.
</p>
<p align="center">
  <img alt="Windows x64" src="https://img.shields.io/badge/Windows-x64-dc1f3a?style=for-the-badge&amp;labelColor=18181b">
  <a href="https://github.com/anomalyco/blood"><img alt="Blood 0.0.23" src="https://img.shields.io/badge/Blood-0.0.23-dc1f3a?style=for-the-badge&amp;labelColor=18181b"></a>
  <img alt="Direct3D 12" src="https://img.shields.io/badge/Direct3D-12-dc1f3a?style=for-the-badge&amp;labelColor=18181b">
  <a href="LICENSE"><img alt="MIT license" src="https://img.shields.io/badge/License-MIT-dc1f3a?style=for-the-badge&amp;labelColor=18181b"></a>
</p>
<p align="center">
  <a href="#quick-start">Quick start</a> ·
  <a href="#studio">Studio</a> ·
  <a href="#cli">CLI</a> ·
  <a href="#ai-director">AI Director</a> ·
  <a href="#mcp-server">MCP</a> ·
  <a href="#build-and-test">Build from source</a>
</p>

> [!NOTE]
> **Active Development (Work in Progress):** Lucravex is currently under active development. Features, UI layouts, and `.bf` project internals are still evolving—expect rapid updates and occasional breaking changes.

![Lucravex editing a website walkthrough with a framed preview, canvas controls and four timeline tracks](docs/studio.png)

Lucravex keeps the source video separate from your edits. Record a walkthrough once, then make a widescreen tutorial and a vertical clip from the same project. Adjust the focus of each zoom, cut pauses and add short labels without recording again.

The editor runs locally in Blood UI with Direct3D 12. Recording and manual editing work without an AI provider.

## Quick start

1. Use **Windows x64** with a Direct3D 12 capable GPU. Extract the entire `lucravex-win-x64.zip` package, or [build it from source](#build-and-test). Keep `docs/` next to `lucravex.exe` for the artwork and fonts.
2. Install [FFmpeg](https://ffmpeg.org/download.html) with the `libx264` and `libx264rgb` encoders. Put `ffmpeg.exe` on your `PATH` or set [a custom path](#ffmpeg-setup).
3. Launch **Lucravex** and choose **New recording**. Select a display or window, choose 30 or 60 fps and set the cursor and audio options.
4. Click **Start recording**. In **Save As**, choose a new project name. Click **Stop recording** when you finish to open the editor.
5. Trim the clip, adjust the zooms and press **Ctrl+S**. Choose **MP4** or **GIF** in the upper right, then click **Export**.

| Home | Capture settings |
| :---: | :---: |
| [![Home with recording defaults and project actions](docs/home.png)](docs/home.png) | [![Display, frame rate, cursor, audio and shortcut controls](docs/recorder.png)](docs/recorder.png) |

**Already have a video?** Choose **Open or import** for a `.bf` project or an MP4, MKV, MOV or WebM file. Import creates a project and source video beside the original. Imported videos have no recorded click history, so place zooms manually.

### Project files

| File | What it contains |
| --- | --- |
| `demo.bf` | SQLite project with the event timeline and saved edits |
| `demo.source.mkv` | Source video used for playback and export |
| `demo.mp4` or `demo.gif` | Finished file to share |

**Move the `.bf` and `.source.mkv` together.** Keep the original source filename. A project alone cannot restore its video. Save and close the project before copying it. Lossless recording needs substantial free space, especially when recovering missed frames.

### FFmpeg setup

If Lucravex reports **Cannot run ffmpeg.exe**, run the following in PowerShell from the extracted folder. Replace the example path with your executable. The override takes precedence over `PATH` for apps launched from this session.

```powershell
$env:LUCRAVEX_FFMPEG = 'C:\Tools\ffmpeg\bin\ffmpeg.exe'
& $env:LUCRAVEX_FFMPEG -hide_banner -encoders | Select-String 'libx264'
.\lucravex.exe
```

For launches from Explorer, set `LUCRAVEX_FFMPEG` as a Windows user environment variable and reopen Lucravex.

## Studio

| Panel | What you can change |
| --- | --- |
| **Canvas** | Pick a gradient or wallpaper. Set padding, corners, inset and shadow. Crop browser chrome or the taskbar. Choose 16:9, 1:1, 9:16 or 4:3. |
| **Motion** | Set the zoom animation, motion blur, cursor size, click ripples and shortcut overlay. Review cuts and speed segments. |
| **Zoom** | Add a keyframe, drag the preview to set its focus, then adjust magnification from 1× to 3× and set the hold time. |
| **Labels** | Add a text overlay at the playhead. Each label can contain up to 64 UTF-8 bytes. |
| **Presets** | Save a look, reuse a built-in style or set export quality to source size, 720p, 1080p, 1440p or 4K. |

### Timeline

| Track | How to edit |
| --- | --- |
| **Video** | Drag the trim handles or use **Set in** and **Set out**. **Cut 1.5s** removes time at the playhead. Remove a cut in **Motion**. |
| **Zoom** | Drag a diamond to retime the zoom. Use **‹** or **›** in the Zoom panel for 250 ms steps. |
| **Speed** | Click **2×** to add a segment and change its multiplier in **Motion**. The speed button beside **Mute** affects the entire clip, including export. |
| **Text** | Choose **Add at playhead** in **Labels**. Drag a segment to move it or either end to resize it. Speed segments work the same way. |

**Snap** aligns edits to nearby boundaries. **Grid** shows composition guides only in the preview. Click the dimensions above the preview to open export settings. The time counter uses minutes, seconds and frames on a 60 fps timeline.

| Shortcut | Action |
| --- | --- |
| `Space` | Play or pause |
| `←` / `→` | Step one frame |
| `Ctrl+Z` / `Ctrl+Y` | Undo or redo up to 32 manual edits in this session |
| `Ctrl+S` | Save the project |

<details>
<summary><strong>Audio, shortcut capture and privacy</strong></summary>

- Audio starts **off**. WASAPI can record the default microphone, system output or both mixed into one track. System audio can include other apps.
- MP4 carries recorded audio. GIF is silent. **Mute** affects preview only. Speed changes also change pitch. For clips up to an hour, Studio requests waveform peaks from FFmpeg.
- The shortcut overlay recognizes Ctrl+S, Alt+Left, Enter and Esc. Ordinary typed characters stay out of event metadata. Visible passwords, notifications and private messages can still appear in the video.
- Interrupted jobs can leave partial media and raw PCM audio on disk. Check the recording folder before sharing it.

</details>

## CLI

From PowerShell, record a 15-second demo with automatic zooms, then open the project in Studio.

```powershell
.\lucravex.exe record --duration 15s --auto-zoom --out demo.mp4
.\lucravex.exe demo.bf
```

CLI capture targets **60 fps, video only**. Use a new output name for each run. The recorder refuses to overwrite an existing project, source or export.

| Option | Meaning |
| --- | --- |
| `--duration 15s` | Whole seconds from 1 to 86,400 |
| `--monitor 2` | Select a monitor by its one-based index |
| `--window 123456` | Select a window by its decimal HWND instead of a monitor |
| `--auto-zoom` | Generate zooms from recorded clicks |
| `--native-cursor` | Use the system cursor |
| `--out demo.mp4` | Write an MP4 or GIF alongside the project and source |

## AI Director

Install and authenticate a supported CLI separately. Select `claude`, `opencode`, `codex`, `gemini` or `ollama` with `--ai`. The `edit` command works on a snapshot and renders a new file, leaving the original project unchanged.

```powershell
.\lucravex.exe edit demo.bf --ai claude --effort medium --prompt "Cut long pauses and zoom in on the first click." --out short.mp4
```

Lucravex sends a JSON brief to the CLI over standard input. It includes the prompt, effort, duration, selection, normalized clicks, idle intervals and local asset IDs. The brief excludes video, images, file paths, keystrokes and window names. A provider may forward or log the brief. Keep sensitive information out of prompts.

<details>
<summary><strong>Provider settings and JSON response format</strong></summary>

Use a trusted CLI configuration. Gemini runs in a temporary folder with session-only workspace trust and a deny-all tool policy. The local Ollama integration uses `llama3.2`.

Set app-specific preferences in `%LOCALAPPDATA%\Lucravex\providers.ini` if needed. Select the provider with `--ai`. Omit an entry to use that CLI's default. No automatic provider switching occurs on failure.

```ini
[models]
gemini=gemini-3.1-flash-lite
```

Use `gemini --list-models` or `opencode models` to check available names. The models section accepts `claude`, `opencode`, `codex` and `gemini`. OpenCode uses the `provider/model` format. Keep credentials in your CLI. Local gateway configurations require their service to be running.

The CLI must return one UTF-8 JSON object within 120 seconds and 64 KiB.

```json
{
  "trim": {
    "start_ms": 0,
    "end_ms": 1500
  },
  "cut_ranges": [
    {
      "start_ms": 500,
      "end_ms": 750
    }
  ],
  "zoom_keyframes": [
    {
      "at_ms": 100,
      "x": 0.5,
      "y": 0.4,
      "zoom": 2
    }
  ],
  "speed_ramps": [
    {
      "start_ms": 1000,
      "end_ms": 1500,
      "from_speed": 2,
      "to_speed": 2
    }
  ],
  "callouts": [
    {
      "start_ms": 100,
      "end_ms": 450,
      "text": "Demo"
    }
  ]
}
```

All five fields are required. Use null for unchanged trim and empty arrays for unused operations. Use sorted, non-overlapping intervals in integer source milliseconds. Coordinates range from 0 to 1, zoom from 1 to 3 and speed from 0.5 to 3. Labels allow 64 UTF-8 bytes. Low, medium and max allow 12, 36 and 96 operations respectively. Invalid responses are rejected as a whole.

</details>

## MCP server

Run `lucravex.exe mcp` as a local stdio server. Add this entry to a client that supports `mcpServers` and replace the executable path with your own.

```json
{
  "mcpServers": {
    "lucravex": {
      "command": "C:\\Path\\To\\lucravex.exe",
      "args": ["mcp"]
    }
  }
}
```

| Tool | Action |
| --- | --- |
| `lucravex_list_sources` | List monitors and visible windows with their IDs |
| `lucravex_inspect_project` | Read project dimensions, timing, click data and settings |
| `lucravex_apply_edit` | Write timeline or styling changes to a project |
| `lucravex_record` | Capture a display or window and create a project and export |
| `lucravex_export` | Render an existing project to a new MP4 or GIF |

Only connect clients you trust. They can request screen recordings and modify projects. Start with `lucravex_inspect_project` to check the selected file before applying edits.

## Build and test

Use Windows x64 with [Blood 0.0.23](https://github.com/anomalyco/blood), Clang, the Windows SDK and either `llvm-rc.exe` or `rc.exe`. Run these commands from the repository root in PowerShell with the toolchain active.

```powershell
blood pkg fetch
blood check
blood test --frozen
blood lint --frozen
.\windows\build.ps1
.\dist\lucravex.exe
```

The build produces `dist/lucravex.exe` and `dist/lucravex-win-x64.zip`. FFmpeg and AI CLIs are separate dependencies. For tests without FFmpeg, use `blood test --frozen --skip-tag ffmpeg`.

<details>
<summary><strong>Native tests and capture checks</strong></summary>

The `ffmpeg` test simulates missed frames in the middle and at the end of a recording at 30 and 60 fps. It decodes the exported MP4 to check flash timing, audio alignment within one output frame and sound during the final gap. It uses synthetic pixels and PCM without opening a microphone or capturing the desktop.

```powershell
clang windows/tests/bridges.c -lole32 -o "$env:TEMP/lucravex-bridges.exe"
& "$env:TEMP/lucravex-bridges.exe"
```

Run the bridge executable with `--playback` to check the default output device with silence. The native tests inject timestamped audio packets and split CLI error messages without opening the microphone or contacting providers.

For optional hardware checks, run these from the repository root. Capture tests require Python 3 with the Windows `py` launcher. They target only their own animated window, check the crimson rectangle color and motion in each third of the recording and leave the project and media in the Windows temporary directory.

```powershell
clang windows/tests/compositor.c -ld3d11 -ld3dcompiler -o "$env:TEMP/lucravex-gpu.exe"
& "$env:TEMP/lucravex-gpu.exe"
.\windows\tests\capture.ps1
.\windows\tests\capture.ps1 -Height 2160 -Seconds 3
```

</details>

<details>
<summary><strong>Rendering options and historical performance measurements</strong></summary>

Studio presents through Direct3D 12. CPU zoom and pan reuse source columns and repeated rows. Try `$env:LUCRAVEX_COMPOSITOR = 'gpu'` before launching to opt into a Direct3D 11 compute shader for zoomed images of at least 400,000 pixels. Preview stays on the CPU at its current resolution. The CPU handles overlays and falls back automatically if GPU initialization or rendering fails. FFmpeg still receives RGBA through a pipe.

Median wall time over three local Windows x64 runs on Ryzen 7 6800H with integrated Radeon graphics, Blood 0.0.23 and FFmpeg 6.1.1. Each run exported a 60-frame MP4 from 90 synthetic input frames with a cut, zoom, speed change and callout. Times include decoder and encoder startup. Decoded frame checksums matched the original build in every run.

| Output | Original CPU | Optimized CPU (default) | GPU zoom |
| --- | ---: | ---: | ---: |
| 1920 × 1080 | 1.502 s | 1.223 s | 1.503 s |
| 3840 × 2160 | 7.022 s | 5.615 s | 6.728 s |

**Capture** was measured separately with an animated Windows test window on a 1920 × 1200, 60 Hz desktop. The CLI writes each RGBA frame to FFmpeg in a single Windows pipe write. All runs targeted a 60 fps timeline.

| Window | Duration | Output frames | Repeats | New frames/s | Previous frames/s |
| --- | ---: | ---: | ---: | ---: | ---: |
| 1920 × 1080 | 15 s | 900 | 26 | 58.3 | 52.7 |
| 3840 × 2160 | 3 s | 180 | 14 | 55.3 | 41.0 |
| 3840 × 2160 (repeat run) | 3 s | 180 | 30 | 50.0 | 41.0 |

New frames/s counts frames delivered by Windows Graphics Capture, excluding repeats. Two delivered frames can still contain identical pixels. The previous build used two capture buffers. The measured build uses three, waits up to 7 ms for late updates and converts BGRA to RGBA four pixels at a time on CPUs with SSSE3. Throughput depends on the source, display, encoder and hardware. Studio also uploads a live preview. When encoding falls behind, both Studio and CLI restore missed ticks using the previous frame before saving. Allow space for a second temporary lossless video during that pass.

</details>

## Credits and license

Lucravex is released under the [MIT License](LICENSE).

- [Blood](https://github.com/anomalyco/blood) provides the language, native UI and SQLite integration.
- The [OpenScreen editor kit](https://github.com/getopenscreen/openscreen/tree/8ac7801/design/ui_kits/editor) inspired the editor layout and timeline controls.
- Windows resource embedding draws on [Bloodforge](https://github.com/luciaans/Bloodforge) under its MIT license.
- [Inter 4.1](https://github.com/rsms/inter/releases/tag/v4.1) ships under the [SIL Open Font License](docs/fonts/LICENSE.txt).
