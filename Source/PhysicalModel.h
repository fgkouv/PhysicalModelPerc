#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <algorithm>
#include <cmath>
#include <vector>

class MembraneModel
{
public:
    struct Params
    {
        double sampleRate = 44100.0;
        int midiNote = 60;
        float stiffness01 = 0.0f;   // [0, 1] -> Young's modulus
        float damping01 = 0.1f;     // [0, 1] -> sigma0
        float thickness = 0.05f;    // [0.05, 0.1] m
        int materialId = 1;         // 1 = Bright metallic, 2 = Dark woody
        float tension = 100.0f;
        float minLength = 0.5f;
        float maxLength = 1.5f;
        int maxGridModes = 24;      // 24x24 = 576 modes max for RT safety
    };

    explicit MembraneModel(const Params& params);

    void reset();
    float renderSample();
    bool isFinished(int totalSamplesRendered) const noexcept { return totalSamplesRendered >= durationSamples; }

private:
    static constexpr double kPi = juce::MathConstants<double>::pi;
    static constexpr double kPoisson = 0.3;

    int numModes1D = 1;
    int durationSamples = 44100;
    int strikeSamples = 220;
    int sampleIndex = 0;

    double gammaLoss = 5.0;
    double sampleRate = 44100.0;

    std::vector<double> coeffCur;
    std::vector<double> coeffPrev;
    std::vector<double> coeffForce;
    std::vector<double> spatial;
    std::vector<double> state1;
    std::vector<double> state2;
    std::vector<double> excitation;
    
    const float ampFactor = 1e3; // Amplification factor to compensate for equation low output
};
