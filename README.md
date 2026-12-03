<p align="center"><img src="openprocess/Resources/icon/openprocess_1024.png" width="96" alt="openprocess icon">&nbsp;&nbsp;<img src="openprocess/Resources/icon/openfield_1024.png" width="96" alt="openfield icon">&nbsp;&nbsp;<img src="quell/Resources/icon/icon_1024.png" width="96" alt="quell icon"></p>

# poppsphere bundle

Three instruments and effects in one download, for **macOS, Windows and Linux**, each with a PDF manual.

| | what it is | formats |
|---|---|---|
| **[openprocess](openprocess/)** | a loop workspace after Oval's *ovalprocess*: an 8 × 8 browser of loops, a play area (left/right, loud/soft), effects, presets, snapshots and a timeline up to **30 minutes** that zooms, cutting or **gliding smoothly** between scenes | instrument and effect (**openprocess fx**): VST3 · AU · LV2; app |
| **[openfield](openprocess/README.md#openfield)** | openprocess as an **Ambisonics encoder**: the play area is the sphere around you, a plan view sets distance, sounds orbit, swing, rise and drift, the live input can be placed in the space; ACN/SN3D 1st–7th order, **7th (64 channels) by default**, AmbiX renders | instrument and effect (**openfield fx**): VST3 · **CLAP** · AU · LV2; app |
| **[Quell](quell/)** | a dynamic resonance suppressor: hundreds of tiny compressors across the spectrum, cutting peaks only while they ring | VST3 · AU · LV2 · app |

Manuals: [openprocess](openprocess/docs/manual/openprocess%20Manual.pdf) ·
[openfield](openprocess/docs/manual-field/openfield%20Manual.pdf) ·
[Quell](quell/docs/manual/manual.pdf) (also inside every download).

## Download and install

Get the zip for your system from **[Releases](https://github.com/femifleming/poppsphere-bundle/releases/latest)**:
`poppsphere-bundle-macOS.zip`, `poppsphere-bundle-Windows.zip` or `poppsphere-bundle-Linux.tar.gz`.
Each holds one folder per product, with its manual.

| system | VST3 | other formats | app |
|---|---|---|---|
| macOS | `~/Library/Audio/Plug-Ins/VST3` | `.component` → `~/Library/Audio/Plug-Ins/Components`, `.clap` (openfield) → `~/Library/Audio/Plug-Ins/CLAP` | `.app` → `/Applications` |
| Windows | `C:\Program Files\Common Files\VST3` | `.clap` (openfield) → `C:\Program Files\Common Files\CLAP` | `.exe` |
| Linux | `~/.vst3` | `.lv2` → `~/.lv2`, `.clap` (openfield) → `~/.clap` | run the binary (ALSA or JACK) |

There are no VST2 builds any more (since 1.5): use the VST3 (or, for openfield, the CLAP).

On a Mac, Homebrew installs them in one line each (first `brew tap femifleming/tap`):

```
brew install --cask openprocess openfield quell
```

The macOS builds are universal (Apple silicon + Intel) and signed ad hoc, not notarised: the Homebrew casks clear the
quarantine flag; if you install by hand, right-click the app → Open the first time, or run
`xattr -dr com.apple.quarantine <file>`.

## In a DAW

All three are plug-ins first; the apps are the same thing with their own window.

- **openprocess** and **openfield** each come twice. The plain one is an **instrument**: it goes on an instrument / MIDI
  track and plays by itself. **openprocess fx** and **openfield fx** are the same workspace as an **effect**: they go on an
  audio track (or after an instrument) and work on what comes in — openprocess fx lets the track through and can capture
  and chop it, openfield fx is an Ambisonics encoder for the track, which starts out placed straight ahead.
- **The host's transport** can run the timeline: the **flag | host** switch at the bottom left. With *host* the piece
  starts and stops with the DAW, at the DAW's position, also in an export.
- **Automation**: Master, Timeline Play, Follow Host, Recall Snapshot and, for each of the 24 sounds of the play area, its
  place, level and loop part ("Sound 01 Pan", "Sound 01 Level", …; in openfield Around, Height, Distance). Dragging a sound
  moves its parameters, so a host can record it.
- **Sessions** keep everything: play area, reels, timeline, loaded sounds, parameters and the size of the window.
- **Quell** is an effect; it only takes stereo outside VST3, so no host can fold a stereo track to mono through it.

**Ableton Live**: Browser → *Plug-Ins* → *VST3* (or *Audio Units*) → *poppsphere*. Drag **openprocess** or
**openfield** onto a MIDI track, **openprocess fx**, **openfield fx** or **Quell** onto any track. Live's tracks are stereo,
so openfield plays its stereo preview there; *render to file* in the plug-in still writes the full Ambisonic file.
After installing a new version: *Settings → Plug-Ins → Rescan*.

**REAPER**: any track takes either kind. For openfield give the track 64 channels (7th order, the default; 16 for 3rd),
then insert it and put a decoder of that order after it. On a narrower track the highest order that fits comes out by
itself. The manuals have a chapter on all of this.

**openfield at high resolution** (1.5): 7th order is the default; each sound's place glides across every host block and
is encoded anew every 16 samples (before: one place per host block, a new encoding every 256 samples), and its loops are
read with cubic instead of linear interpolation. About 4.3 % of one core for twelve moving sounds at 7th order (1.4 at
its 3rd-order default: 1.6 %; at the same order 1.5 costs no more than 1.4). The Audio Unit still starts at 3rd order.

## Build from source

```
git clone --recursive https://github.com/femifleming/poppsphere-bundle
cd poppsphere-bundle
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release        # macOS universal: add -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"
cmake --build build --target openprocess_All openfield_All openprocess_fx_All openfield_fx_All Quell_All
```

openfield's CLAP comes from [clap-juce-extensions](https://github.com/free-audio/clap-juce-extensions) (the submodule
`third_party/clap-juce-extensions`, pinned to a commit), patched while CMake configures so that its 64-channel output is a
CLAP Ambisonic port (ACN / SN3D); see `cmake/Clap.cmake`. `openfieldTest --bench out.wav [order]` times twelve moving
sounds on a 64-channel bus.

Tests: `openprocessTest`, `openfieldTest`, `QuellTest` (same build). Linux needs the usual JUCE packages
(see `.github/workflows/build.yml`). Every push builds and tests all three on all three systems; a `v*` tag publishes
a release.

## Licence

AGPL-3.0 (JUCE). clap-juce-extensions is MIT-licensed. VST is a trademark of Steinberg Media Technologies GmbH. openprocess is an independent homage to ovalprocess, not made or endorsed by
Markus Popp / Oval. Quell is not affiliated with oeksound.
