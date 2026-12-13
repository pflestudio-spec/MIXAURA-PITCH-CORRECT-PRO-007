#include "PitchCorrectorEngine.h"

#include <array>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <vector>

namespace {
void require(bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        std::exit(1);
    }
}

void testSettingsClamp() {
    mixaura::pitch::PitchCorrectorEngine engine;
    engine.prepare(48000.0, 512, 1);
    mixaura::pitch::Settings settings;
    settings.tonic = -1;
    settings.correctionAmount = 2.0f;
    settings.retuneMs = 0.0f;
    engine.setSettings(settings);
    require(engine.getSettings().tonic == 11, "tonic wraps into 0..11");
    require(engine.getSettings().correctionAmount == 1.0f, "amount clamps to 1");
    require(engine.getSettings().retuneMs >= 5.0f, "retune time has a safe minimum");
}

void testPassesSilenceWithoutNan() {
    mixaura::pitch::PitchCorrectorEngine engine;
    engine.prepare(48000.0, 512, 1);
    std::array<float, 512> in{};
    std::array<float, 512> out{};
    const float* inputs[] = { in.data() };
    float* outputs[] = { out.data() };
    engine.process(inputs, outputs, static_cast<int>(in.size()));
    for (float sample : out) require(std::isfinite(sample), "silence output is finite");
}

void testTracksReferenceTone() {
    mixaura::pitch::PitchCorrectorEngine engine;
    engine.prepare(48000.0, 512, 1);
    std::array<float, 512> in{};
    std::array<float, 512> out{};
    const float* inputs[] = { in.data() };
    float* outputs[] = { out.data() };
    double phase = 0.0;
    for (int block = 0; block < 8; ++block) {
        for (int i = 0; i < 512; ++i) {
            in[static_cast<std::size_t>(i)] = 0.2f * std::sin(static_cast<float>(phase));
            phase += 2.0 * 3.14159265358979323846 * 220.0 / 48000.0;
        }
        engine.process(inputs, outputs, static_cast<int>(in.size()));
    }
    const auto pitch = engine.lastPitch();
    require(pitch.voiced, "220 Hz reference tone is detected as voiced");
    require(std::abs(pitch.frequencyHz - 220.0f) < 3.0f, "reference tone frequency is accurate");
}
}

int main() {
    testSettingsClamp();
    testPassesSilenceWithoutNan();
    testTracksReferenceTone();
    std::cout << "MixAura Pitch Corrector DSP smoke tests passed\n";
    return 0;
}
