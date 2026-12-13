#include "PitchCorrectorEngine.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace mixaura::pitch {
namespace {
constexpr float pi = 3.14159265358979323846f;
constexpr float yinThreshold = 0.15f;
constexpr int analysisIntervalMs = 20;

constexpr bool noteAllowed(int note, Scale scale) noexcept {
    static constexpr bool major[12] =
        { true, false, true, false, true, true, false, true, false, true, false, true };
    static constexpr bool minor[12] =
        { true, false, true, true, false, true, false, true, true, false, true, false };
    if (scale == Scale::Chromatic) return true;
    const int degree = (note % 12 + 12) % 12;
    return scale == Scale::Major ? major[degree] : minor[degree];
}
}

float PitchCorrectorEngine::clamp01(float value) noexcept {
    return std::max(0.0f, std::min(1.0f, value));
}

void PitchCorrectorEngine::prepare(double sampleRate, int maxBlockSize, int channels) {
    sampleRate_ = std::max(8000.0, sampleRate);
    maxBlockSize_ = std::max(1, maxBlockSize);
    channels_ = std::max(1, std::min(channels, 2));

    // Cheaper preset spreads the spectral work across intervals. The shifter owns
    // its working buffers; all host-facing scratch memory is allocated here.
    shifter_.presetCheaper(channels_, static_cast<float>(sampleRate_), true);
    shifter_.setFormantBase(0.0f);
    shifter_.setFormantFactor(1.0f);
    shifter_.reset();

    outputStorage_.assign(static_cast<std::size_t>(channels_),
                          std::vector<float>(static_cast<std::size_t>(maxBlockSize_), 0.0f));
    outputPointers_.resize(static_cast<std::size_t>(channels_));
    for (int c = 0; c < channels_; ++c)
        outputPointers_[static_cast<std::size_t>(c)] = outputStorage_[static_cast<std::size_t>(c)].data();

    analysis_.fill(0.0f);
    writeIndex_ = samplesCollected_ = 0;
    samplesSinceAnalysis_ = 0;
    currentShift_ = 0.0f;
    lastPitch_ = {};
}

void PitchCorrectorEngine::reset() noexcept {
    analysis_.fill(0.0f);
    writeIndex_ = samplesCollected_ = 0;
    samplesSinceAnalysis_ = 0;
    currentShift_ = 0.0f;
    lastPitch_ = {};
    shifter_.reset();
}

void PitchCorrectorEngine::setSettings(const Settings& settings) noexcept {
    settings_ = settings;
    settings_.tonic = (settings_.tonic % 12 + 12) % 12;
    settings_.correctionAmount = clamp01(settings_.correctionAmount);
    settings_.formantAmount = clamp01(settings_.formantAmount);
    settings_.retuneMs = std::max(5.0f, std::min(500.0f, settings_.retuneMs));
    settings_.referenceA = std::max(400.0f, std::min(480.0f, settings_.referenceA));
}

int PitchCorrectorEngine::latencySamples() const noexcept {
    return shifter_.inputLatency() + shifter_.outputLatency();
}

PitchEstimate PitchCorrectorEngine::detectPitch() const noexcept {
    PitchEstimate result{};
    if (samplesCollected_ < analysisSize) return result;

    const int minLag = std::max(2, static_cast<int>(sampleRate_ / 1000.0));
    const int maxLag = std::min(static_cast<int>(analysisSize / 2),
                                static_cast<int>(sampleRate_ / 65.0));
    if (maxLag <= minLag + 2) return result;

    // YIN difference function. The fixed-size circular history is read in
    // chronological order without allocating or locking on the audio thread.
    std::array<float, analysisSize> frame{};
    const std::size_t start = writeIndex_;
    float mean = 0.0f;
    for (std::size_t i = 0; i < analysisSize; ++i) {
        frame[i] = analysis_[(start + i) % analysisSize];
        mean += frame[i];
    }
    mean /= static_cast<float>(analysisSize);

    float energy = 0.0f;
    for (float& sample : frame) {
        sample -= mean;
        energy += sample * sample;
    }
    if (energy < 1.0e-7f) return result;

    std::array<float, analysisSize / 2 + 1> difference{};
    for (int tau = 1; tau <= maxLag; ++tau) {
        float sum = 0.0f;
        const int limit = static_cast<int>(analysisSize) - tau;
        for (int i = 0; i < limit; ++i) {
            const float delta = frame[static_cast<std::size_t>(i)] -
                                frame[static_cast<std::size_t>(i + tau)];
            sum += delta * delta;
        }
        difference[static_cast<std::size_t>(tau)] = sum;
    }

    float running = 0.0f;
    std::array<float, analysisSize / 2 + 1> cmnd{};
    cmnd[0] = 1.0f;
    for (int tau = 1; tau <= maxLag; ++tau) {
        running += difference[static_cast<std::size_t>(tau)];
        cmnd[static_cast<std::size_t>(tau)] =
            running > 0.0f ? difference[static_cast<std::size_t>(tau)] *
                                 static_cast<float>(tau) / running : 1.0f;
    }

    int bestLag = -1;
    for (int tau = minLag; tau <= maxLag; ++tau) {
        if (cmnd[static_cast<std::size_t>(tau)] < yinThreshold) {
            while (tau + 1 <= maxLag &&
                   cmnd[static_cast<std::size_t>(tau + 1)] <
                       cmnd[static_cast<std::size_t>(tau)])
                ++tau;
            bestLag = tau;
            break;
        }
    }
    if (bestLag < 0) {
        float best = yinThreshold;
        for (int tau = minLag; tau <= maxLag; ++tau) {
            if (cmnd[static_cast<std::size_t>(tau)] < best) {
                best = cmnd[static_cast<std::size_t>(tau)];
                bestLag = tau;
            }
        }
        if (bestLag < 0 || best > 0.30f) return result;
    }

    // Parabolic interpolation reduces quantisation error between lag bins.
    float refinedLag = static_cast<float>(bestLag);
    if (bestLag > minLag && bestLag < maxLag) {
        const float left = cmnd[static_cast<std::size_t>(bestLag - 1)];
        const float centre = cmnd[static_cast<std::size_t>(bestLag)];
        const float right = cmnd[static_cast<std::size_t>(bestLag + 1)];
        const float denominator = left - 2.0f * centre + right;
        if (std::abs(denominator) > 1.0e-9f)
            refinedLag += 0.5f * (left - right) / denominator;
    }

    result.frequencyHz = static_cast<float>(sampleRate_) / refinedLag;
    result.midiNote = 69.0f + 12.0f *
        std::log2(result.frequencyHz / settings_.referenceA);
    result.confidence = clamp01(1.0f - cmnd[static_cast<std::size_t>(bestLag)]);
    result.voiced = result.frequencyHz >= 65.0f && result.frequencyHz <= 1000.0f &&
                    result.confidence >= 0.70f;
    return result;
}

float PitchCorrectorEngine::quantizeToScale(float midiNote) const noexcept {
    const int base = static_cast<int>(std::floor(midiNote));
    float bestNote = static_cast<float>(base);
    float bestDistance = std::numeric_limits<float>::max();

    for (int candidate = base - 1; candidate <= base + 2; ++candidate) {
        const int relative = (candidate - settings_.tonic + 120) % 12;
        if (!noteAllowed(relative, settings_.scale)) continue;
        const float distance = std::abs(midiNote - static_cast<float>(candidate));
        if (distance < bestDistance) {
            bestDistance = distance;
            bestNote = static_cast<float>(candidate);
        }
    }
    return bestNote;
}

float PitchCorrectorEngine::smoothShift(float targetSemitones, int samples) noexcept {
    const float timeSeconds = settings_.retuneMs * 0.001f;
    const float coefficient = 1.0f - std::exp(
        -static_cast<float>(samples) / std::max(1.0f, timeSeconds * static_cast<float>(sampleRate_)));
    currentShift_ += coefficient * (targetSemitones - currentShift_);
    return currentShift_;
}

void PitchCorrectorEngine::process(const float* const* input, float* const* output,
                                   int numSamples) noexcept {
    if (numSamples <= 0 || input == nullptr || output == nullptr) return;
    if (numSamples > maxBlockSize_) {
        for (int c = 0; c < channels_; ++c)
            std::copy_n(input[c], numSamples, output[c]);
        return;
    }

    for (int i = 0; i < numSamples; ++i) {
        float mono = 0.0f;
        for (int c = 0; c < channels_; ++c) mono += input[c][i];
        mono /= static_cast<float>(channels_);
        analysis_[writeIndex_] = mono;
        writeIndex_ = (writeIndex_ + 1) % analysisSize;
        samplesCollected_ = std::min(analysisSize, samplesCollected_ + 1);
    }

    samplesSinceAnalysis_ += numSamples;
    const int analysisInterval = std::max(1, static_cast<int>(
        sampleRate_ * analysisIntervalMs / 1000.0));
    if (samplesSinceAnalysis_ >= analysisInterval && samplesCollected_ == analysisSize) {
        samplesSinceAnalysis_ %= analysisInterval;
        lastPitch_ = detectPitch();
    }

    float targetShift = 0.0f;
    if (settings_.enabled && lastPitch_.voiced && settings_.scale != Scale::Chromatic) {
        const float targetMidi = quantizeToScale(lastPitch_.midiNote);
        targetShift = (targetMidi - lastPitch_.midiNote) * settings_.correctionAmount;
    }
    const float shift = smoothShift(targetShift, numSamples);
    shifter_.setTransposeSemitones(shift);
    if (lastPitch_.voiced)
        shifter_.setFormantBase(lastPitch_.frequencyHz / static_cast<float>(sampleRate_));
    // Keep the spectral envelope anchored while transposing the fundamental.
    // The user-facing formant control remains intentionally unexposed until its
    // perceptual range is calibrated with vocal regression material.
    shifter_.setFormantFactor(1.0f, true);

    shifter_.process(input, numSamples, outputPointers_.data(), numSamples);
    for (int c = 0; c < channels_; ++c)
        std::copy_n(outputPointers_[static_cast<std::size_t>(c)], numSamples, output[c]);
}

} // namespace mixaura::pitch
