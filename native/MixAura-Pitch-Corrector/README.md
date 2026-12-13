# MixAura Pitch Correct — native DSP and VST3 starter

This is a separate native project for **Mix Aura Pitch Correct**, the preparation stage that moves off-scale sung notes toward the selected scale before a separate autotune plugin. It does not reuse the MixAura Vocal Mix processor or the MixAura AT project.

## Engine

- **Pitch shifting:** Signalsmith Stretch 1.3.2, pinned to upstream revision `57b93f4e9206a089a45387eaa39bdc9f310d3308`. It is a C++ pitch/time-shifting backend under the MIT license.
- **Pitch tracking:** a YIN-style periodicity detector implemented in this project.
- **Correction logic:** nearest permitted scale note, confidence gate, smoothing, reference tuning, and chromatic/major/natural-minor scale choices.
- **Formants:** pitch compensation is enabled in the Signalsmith backend; the dedicated formant amount control is intentionally not exposed until calibrated with vocal regression material.
- **Plugin wrapper:** JUCE VST3 + Standalone target, with host-reported processing latency and automatable key/scale/amount/transition controls.

Upstream documentation:
- https://github.com/Signalsmith-Audio/signalsmith-stretch
- https://github.com/Signalsmith-Audio/linear

## Build

Requires CMake 3.24+, Git, and a C++17 compiler. The first configure fetches JUCE 7.0.12, Signalsmith Stretch and its Signalsmith Linear dependency.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

The VST3 target is `MixAuraPitchCorrect_VST3`. The standalone target is `MixAuraPitchCorrect_Standalone`.

## Validation status

The source tree and CMake target have been added, but this Zite sandbox does not have CMake or a C++ compiler installed, so the native project has **not** been compiled or audio-tested here. The existing React screen is still a visual preview and is not wired to this native engine. Do not distribute this as a finished commercial plugin until it builds on Windows and passes listening/regression tests.

Required next validation: build with Visual Studio 2022 x64, run the DSP tests, then test in FL Studio at 44.1/48/88.2/96 kHz with low/high voices, vibrato, slides, breathy phrases, consonants, silence, mono/stereo, and large host blocks. Compare the dry and corrected renders for tuning error, artifacts, latency and CPU.

## Licensing

Signalsmith Stretch is MIT-licensed; the notice is reproduced in `THIRD_PARTY_NOTICES.md`. Preserve it in source and binary distributions. Signalsmith Linear has its own upstream license, which must also be included from the exact dependency revision.
