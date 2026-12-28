# Gap Noise

**Upward compression and level-dependent distortion.**

Gap Noise is a lightweight mono audio effect for bringing out the quiet parts of a signal. Loud notes pass mostly clean; as they decay, gain and distortion gradually increase, making decays, room tone and background noise rise and break up. A new attack pulls the effect back down. It is designed for guitar, experimental sound processing and expressive manipulation of the spaces between sounds.

## Features

- Upward compression with adjustable threshold, ratio, maximum lift, attack, hold and release.
- Five distortion algorithms: Saturation, Hard Clip, Wavefolder, Asymmetric Fuzz and Bitcrush.
- Independent distortion curve, floor, drive, filtering, tone, blend and output level.
- Three read-only meters for input level, lift and distortion amount; two factory presets: *Void Gaps* and *impro*.
- Mono input and output, zero additional latency, no oversampling and no custom graphical interface. Use the DAW's generic parameter editor.
- Native C++ DSP with DISTRHO Plugin Framework (DPF), designed for minimal CPU use: no per-block memory allocation, coefficient updates only when necessary, and gain computation at control rate.

## Downloads

See [GitHub Releases](https://github.com/enrike/GapNoise/releases). The supported build targets are **Linux x86-64 (LV2 and VST3), Windows x64 (VST3), and macOS 12+ Universal Intel/Apple Silicon (VST3)**. See Releases for the available published binaries. The formats share the same DSP; the original Lua edition remains separate in [ardour-lua-plugins](https://github.com/enrike/ardour-lua-plugins). LV2, VST3 and Lua instances are not interchangeable in saved sessions.

### Linux

Extract the ZIP and copy the complete bundle for the desired format:

```sh
mkdir -p ~/.lv2 ~/.vst3
cp -r GapNoise.lv2 ~/.lv2/
cp -r GapNoise.vst3 ~/.vst3/
```

Restart or rescan your DAW and search for **Gap Noise**. The plugin is mono-only; a stereo track may require a DAW that supports instantiating mono plugins on multiple channels. Preset menus and meter display depend on the host. There is no custom editor or graphical dependency.

### Windows — VST3

Extract the ZIP and copy the complete `GapNoise.vst3` bundle to `C:\Program Files\Common Files\VST3\`. Restart or rescan the DAW. If administrator access is unavailable, check your DAW's user/custom VST3 search path.

### macOS — VST3

Extract the Universal ZIP and copy the complete `GapNoise.vst3` bundle to `~/Library/Audio/Plug-Ins/VST3/` (or `/Library/Audio/Plug-Ins/VST3/` for all users). Restart or rescan the DAW. The bundle targets macOS 12 or later and is ad-hoc signed, not Apple-notarized; the host and macOS security policy may restrict loading. No AU build is provided.

## Controls

| Control | Function | Default |
| --- | --- | --- |
| Threshold | Level below which gain starts increasing | -12 dB |
| Ratio | Upward compression ratio | 3 |
| Max Lift | Maximum gain added to a quiet signal | 36 dB |
| Attack | How quickly lift and distortion decrease when a new note hits | 5 ms |
| Hold | Wait before lift starts increasing again | 0 s |
| Release | How slowly lift grows as the signal decays | 2000 ms |
| Distortion Curve | Shape of the relationship between lift and distortion | 1 |
| Distortion Floor | Minimum distortion when no lift is applied | 0% |
| Max Drive | Distortion drive at full lift | 24 dB |
| Distortion Type | Selects one of five algorithms | Saturation |
| Low Cut / High Cut | Filtering before and after the distorted branch | 120 Hz / 7000 Hz |
| Tone | Output low-pass filter (0% = off) | 0% |
| Distortion Level | Relative gain of the distorted branch | +6 dB |
| Mix | How much the distorted branch replaces the lifted clean signal | 100% |
| Output | Final gain | 0 dB |
| Ceiling | Final sample-peak clipping ceiling | -1 dB |

Start with a low distortion floor to keep loud notes clean. Adjust Threshold according to the incoming signal, then use Release to determine when the decaying sound breaks up. The Hold parameter can delay the onset of the effect. The ceiling is a hard sample-peak clip, not a true-peak limiter.

## Build from source

Linux (Debian / Ubuntu):

```sh
sudo apt install build-essential pkg-config git
bash build.sh
```

The build script fetches the pinned [DISTRHO Plugin Framework](https://github.com/DISTRHO/DPF) revision if needed. The resulting `bin/GapNoise.lv2` and `bin/GapNoise.vst3` bundles can be installed as described above. No GUI libraries are required.

## Tests and performance

The first native build was compared against the unchanged Lua algorithm with synthetic decaying signals, 44.1, 48 and 96 kHz sample rates and all five distortion modes. The difference was zero or numerical rounding noise in those tests. A minimal VST3 host ABI test also instantiated the processor, processed 64,000 samples and checked zero reported latency.

In a local Linux test at 48 kHz / 128 samples, the native LV2 version used approximately 0.1–0.24% of one CPU core, versus around 1–1.4% for the Lua version. This is roughly a 5–10x speedup in that benchmark, not a measurement from Ardour or an assurance of the same speedup on another computer. See [measurements](tests/test-results.txt).

To reproduce the tests (Linux):

```sh
sudo apt install python3-numpy liblua5.4-0
python3 tests/test_gap.py
g++ -std=c++11 -O3 -Isrc -Idpf/distrho/src tests/test_vst3.cpp -ldl -o /tmp/gap-vst3-test
/tmp/gap-vst3-test "$(realpath bin/GapNoise.vst3/Contents/x86_64-linux/GapNoise.so)"
```

The Lua script under `tests/reference/` is only a comparison fixture. The Windows/macOS workflow runs the native VST3 processing ABI smoke test on Windows x64, macOS Intel and Apple Silicon. See the [build runs](https://github.com/enrike/GapNoise/actions) for their current status. Full DAW integration testing is still pending.

## License

Gap Noise is distributed under the MIT license. The original Lua source identifies its author as `custom`; the original attribution is retained in the test fixture. DPF is separately licensed under the ISC license.

An [ixi audio](https://www.ixi-audio.net/) project.
