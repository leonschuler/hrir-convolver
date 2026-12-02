# HRIR Convolver

Real-time binaural audio plugin (JUCE, C++): a single sound source is placed around
the listener by convolving it with HRIRs (head-related impulse responses).

## Build

Needs: CMake, Ninja, Apple Command Line Tools (full Xcode not required).

```bash
git clone --recurse-submodules https://github.com/leonschuler/hrir-convolver.git   # or: git submodule update --init
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build
open "build/HRIRConvolver_artefacts/Debug/Standalone/HRIR Convolver.app"
```

The AU for Logic is built next to it in `build/HRIRConvolver_artefacts/Debug/AU/`.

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
cmake --build build --target ConvolverTests && ctest --test-dir build --output-on-failure
```

Test IRs for listening: `test-data/irs/` (`impulse.wav` = no change, `echo_250ms.wav`, `room_1s.wav`).

## Structure

| File | Role |
|---|---|
| `CMakeLists.txt` | Build script: which formats, which JUCE modules |
| `Source/PluginProcessor.*` | Audio side: `processBlock()` runs on the real-time audio thread |
| `Source/PluginEditor.*` | GUI side: the plugin window, runs on the message thread |
| `Source/TestSource.*` | Built-in test signal (noise bursts / looping WAV) for testing |
| `Source/LevelMeter.*` | The IN/OUT level meters |
| `Source/AudioFileLoader.*` | Reads WAV/AIFF/FLAC and resamples to the device rate |
| `Source/Convolver.*` | FFT convolution with Overlap-Add (Task 2) |
| `tests/ConvolverTests.cpp` | Checks the Convolver against direct convolution |
| `tools/make_test_irs.py` | Generates the test IRs in `test-data/irs/` |

## Roadmap

1. Passthrough plugin (Task 1) ✅
2. Mono Overlap-Add FFT convolution + IR load button (Task 2a, 2b) ✅
3. Stereo / HRIR convolution (2c)
4. Uniformly partitioned convolution for long IRs (2d)
5. HRIR dataset, direction slider, real-time IR exchange (3a–c)
6. Crossfade on IR exchange (3d)
7. Extensions: 2D drag pad, distance via direct/reverb mix, room IR path

## Contributing

Changes go through pull requests: see [CONTRIBUTING.md](CONTRIBUTING.md).

## License

[GNU AGPLv3](LICENSE). The plugin is built with [JUCE](https://juce.com), which is used under its AGPLv3 open-source license.
