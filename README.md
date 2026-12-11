# HRIR Convolver

Real-time binaural audio plugin (JUCE, C++): a single sound source is placed around
the listener by convolving it with HRIRs (head-related impulse responses).

## Build

Works on macOS, Windows and Linux. Everyone gets the **Standalone** app for testing;
the plugin is an **AU** (Logic, macOS only) and a **VST3** (other DAWs, all systems).

First, get the code including JUCE:

```bash
git clone --recurse-submodules https://github.com/leonschuler/hrir-convolver.git
cd hrir-convolver
```

### macOS

Needs: Apple Command Line Tools (`xcode-select --install`), CMake, Ninja (`brew install cmake ninja`).

```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build
open "build/HRIRConvolver_artefacts/Debug/Standalone/HRIR Convolver.app"
```

### Windows

Needs: [Visual Studio 2022](https://visualstudio.microsoft.com/) (free Community edition,
workload "Desktop development with C++", which includes CMake) and Git.

Easiest: in Visual Studio, *File → Open → Folder…* and pick the `hrir-convolver` folder.
Visual Studio reads `CMakeLists.txt` by itself; choose the target `HRIRConvolver_Standalone` and run it.

Or in a terminal:

```bash
cmake -B build
cmake --build build --config Debug
build\HRIRConvolver_artefacts\Debug\Standalone\"HRIR Convolver.exe"
```

### Linux (Ubuntu/Debian)

```bash
sudo apt install build-essential cmake ninja-build libasound2-dev libjack-jackd2-dev \
  libfreetype-dev libfontconfig1-dev libx11-dev libxcomposite-dev libxcursor-dev \
  libxext-dev libxinerama-dev libxrandr-dev libxrender-dev libxi-dev
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build
"./build/HRIRConvolver_artefacts/Debug/Standalone/HRIR Convolver"
```

The plugin files are built next to the Standalone app in `build/HRIRConvolver_artefacts/<config>/AU` and `/VST3`.

## Testing without Logic

The standalone app plays a built-in **test signal** instead of the input (on by default there,
off in Logic): noise bursts, or a looping WAV via *Load test file...*. The **IN/OUT meters** show
the level before and after processing. Sound comes out of the output device chosen in *Options*.

## Architecture map

[docs/architecture.html](docs/architecture.html) is an interactive map of the code: open it in a
browser, click any box for its code, or step through one audio block. It grows with each task;
its content lives in the `ROADMAP`, `NODES` and `EDGES` lists at the top of its script.

## Tests

```bash
cmake --build build --target ConvolverTests && ctest --test-dir build -C Debug --output-on-failure
```

Test IRs for listening: `test-data/irs/` (`impulse.wav` = no change, `echo_250ms.wav`, `room_1s.wav`; stereo fake HRIRs `fake_hrir_left_90.wav`, `fake_hrir_front_0.wav`, `fake_hrir_right_90.wav` for Task 2c, use headphones).

## HRIR datasets

The plugin has the whole-sphere KU100 set (`HRIR_L2702.sofa`) **built in** and starts with it.
Other sets (or a single IR) can be loaded from file with the HRIR button in the header.

The SOFA files are not stored in the repo (third-party data). The build takes `HRIR_L2702.sofa`
from `hrir-data/`, or downloads it there (checksum-verified, see `cmake/builtin_hrir.cmake`).
To get both files for loading and for the tests, run:

```bash
./tools/download_hrirs.sh
```

This puts two SOFA files into `hrir-data/`, both from the Neumann KU100 dummy-head compilation by TH Köln
(B. Bernschütz, "A Spherical Far Field HRIR/HRTF Compilation of the Neumann KU 100", AIA-DAGA 2013,
[zenodo.org/records/3928297](https://zenodo.org/records/3928297), CC-BY 3.0):

| File | Directions | Used for |
|---|---|---|
| `HRIR_CIRC360.sofa` | 360, horizontal plane, 1° steps | Task 3: direction slider |
| `HRIR_L2702.sofa` | 2702, whole sphere | Floor and ceiling reflections from below / above (Room step 3b) |

## Structure

| File | Role |
|---|---|
| `CMakeLists.txt` | Build script: which formats, which JUCE modules |
| `Source/PluginProcessor.*` | Audio side: `processBlock()` runs on the real-time audio thread |
| `Source/PluginEditor.*` | GUI side: the plugin window (layout, tabs, knobs, header menu), runs on the message thread |
| `Source/RoomView.*` | The room as a 3D wireframe (spins, drag to turn) and from above (drag the source) |
| `Source/SourceControls.*` | Direction dial (Angle mode) and XY pad (X / Y mode) |
| `Source/PluginLookAndFeel.*` | Colours and how knobs, switches and buttons are drawn |
| `Source/TestSource.*` | Built-in test signal (noise bursts / looping WAV) for testing |
| `Source/LevelMeter.*` | The IN/OUT level meters |
| `Source/AudioFileLoader.*` | Reads WAV/AIFF/FLAC and resamples to the device rate |
| `Source/Convolver.*` | FFT convolution with Overlap-Add (Task 2); holds a bank of IRs, one per direction (Task 3) |
| `Source/PartitionedConvolver.*` | Uniformly partitioned convolution for long IRs (Task 2d) |
| `Source/EarlyReflections.*` | The wall reflections (1st and 2nd order): a delay line and one HRIR pair per reflection |
| `Source/RoomAcoustics.h` | Room physics: critical distance, image sources, wall reflection |
| `Source/ReverbTail.*` | Generates the synthetic late reverb, one decorrelated tail per ear |
| `Source/SofaLoader.*` | Reads SOFA HRIR datasets into 360 HRIR pairs, one per degree (Task 3a) |
| `Source/HeadTracker.*` | Head-tracking experiment: reads the head rotation from AirPods (Core Motion, macOS 14+; a stub elsewhere) |
| `Source/HeadTrackingLab.*` | Head-tracking experiment overlay with a blind front/back test (Standalone only: "..." menu) |
| `cmake/builtin_hrir.cmake` | Builds the KU100 HRIR set into the plugin (downloads it if missing) |
| `cmake/mysofa.cmake` | Builds [libmysofa](https://github.com/hoene/libmysofa) (`libs/libmysofa`) and zlib if needed |
| `tests/ConvolverTests.cpp` | Checks the Convolver against direct convolution |
| `tools/download_hrirs.sh` | Downloads the HRIR datasets into `hrir-data/` |
| `tools/make_test_irs.py` | Generates the test IRs in `test-data/irs/` |
| `tools/Benchmark.cpp` | CPU and memory benchmark of the audio part. Build: `cmake -B build-release -DCMAKE_BUILD_TYPE=Release && cmake --build build-release --target Benchmark` |

## Roadmap

1. Passthrough plugin (Task 1) ✅
2. Mono Overlap-Add FFT convolution + IR load button (Task 2a, 2b) ✅
3. Stereo / HRIR convolution, one convolver per ear (2c) ✅
4. Uniformly partitioned convolution for long IRs (2d) ✅ (used for the reverb tail)
5. HRIR dataset (SOFA), direction slider, real-time HRIR exchange (3a–c) ✅
6. Crossfade on HRIR exchange (3d) ✅
7. Room, step 1: synthetic late reverb tail, decorrelated per ear (RT60 + level) ✅
8. Room, step 2: distance (direct sound 1/r, reverb stays; optional "Keep loudness") ✅
   - Physical reverb level: room size + RT60 → critical distance (Sabine) → reverb level; "Reverb trim" 0 dB = physical ✅
9. New UI: 3D room view (Room tab) and top view with a draggable source (Source tab), knobs, room presets;
   source position by angle + distance or by X / Y (both automatable) ✅
10. Room, step 3a: early reflections from the 4 walls (image sources), each with its own direction, delay and level ✅
11. Room, step 3b: floor and ceiling reflections, from below / above with the whole-sphere set (`HRIR_L2702.sofa`) ✅
12. Built-in HRIR set (KU100, whole sphere) as the default; loading a file stays an option ✅
13. "Late reverb" switch: hear the direct sound + early reflections on their own ✅
14. Room, step 3c: second-order reflections (18 more, via two walls), optional because of the CPU ✅
15. Head-tracking experiment (Standalone only, AirPods): does turning the head resolve front/back confusion?
    A blind test compares the error rate with tracking off and on ✅

## Contributing

Fork the repository and open a pull request: see [CONTRIBUTING.md](CONTRIBUTING.md).

## License

[GNU AGPLv3](LICENSE). The plugin is built with [JUCE](https://juce.com), which is used under its AGPLv3 open-source license. SOFA files are read with [libmysofa](https://github.com/hoene/libmysofa) (BSD-3-Clause).
