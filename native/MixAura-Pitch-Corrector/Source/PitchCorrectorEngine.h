#pragma once

#include <array>
#include <cstddef>
#include <vector>
#include "signalsmith-stretch.h"

namespace mixaura::pitch {

enum class Scale : int { Chromatic = 0, Major = 1, NaturalMinor = 2 };

struct Settings {
    int tonic = 9;                 // A
    Scale scale = Scale::NaturalMinor;
    float correctionAmount = 1.0f; // 0..1
    float retuneMs = 65.0f;         // smoothing, not a hard-tune speed
    float formantAmount = 1.0f;     // 0..1
    float referenceA = 440.0f;
    bool enabled = true;
};

struct PitchEstimate {
    float frequencyHz = 0.0f;
    float midiNote = 0.0f;
    float confidence = 0.0f;
    bool voiced = false;
};

class PitchCorrectorEngine final {
public:
    static constexpr std::size_t analysisSize = 2048;

    void prepare(double sampleRate, int maxBlockSize, int channels);
    void reset() noexcept;
    void setSettings(const Settings& settings) noexcept;
    const Settings& getSettings() const noexcept { return settings_; }

    // Input and output must be separate buffers. No memory allocation is performed here.
    void process(const float* const* input, float* const* output, int numSamples) noexcept;

    int latencySamples() const noexcept;
    PitchEstimate lastPitch() const noexcept { return lastPitch_; }

private:
    PitchEstimate detectPitch() const noexcept;
    float quantizeToScale(float midiNote) const noexcept;
    float smoothShift(float targetSemitones, int samples) noexcept;
    static float clamp01(float value) noexcept;

    double sampleRate_ = 48000.0;
    int channels_ = 1;
    int maxBlockSize_ = 512;
    Settings settings_{};
    PitchEstimate lastPitch_{};

    std::array<float, analysisSize> analysis_{};
    std::size_t writeIndex_ = 0;
    std::size_t samplesCollected_ = 0;
    int samplesSinceAnalysis_ = 0;
    float currentShift_ = 0.0f;

    signalsmith::stretch::SignalsmithStretch<float> shifter_{};
    std::vector<std::vector<float>> outputStorage_{};
    std::vector<float*> outputPointers_{};
};

} // namespace mixaura::pitch
