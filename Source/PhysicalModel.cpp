#include "PhysicalModel.h"

#include <algorithm>
#include <cmath>

namespace
{
    constexpr double kPi = juce::MathConstants<double>::pi;
    constexpr double kPoisson = 0.3;
    constexpr double kStrikeX = 0.2;            // fraction of the side length
    constexpr double kStrikeY = 0.7;            // fraction of the side length
    constexpr double kStrikeSeconds = 0.005;
}


void MembraneModel::noteOn (const Params& p) noexcept
{
    sampleRate = p.sampleRate > 0.0 ? p.sampleRate : 44100.0;

    const double density = (p.materialId == 1) ? 3050.0 : 10050.0;
    const double young   = juce::jmap (static_cast<double> (p.stiffness01), 0.0, 1.0, 1e9, 1e11);
    const double note    = juce::jlimit (21.0, 108.0, static_cast<double> (p.midiNote));
    const double length  = juce::jmap (note, 21.0, 108.0,     // higher note = smaller
                                       static_cast<double> (p.maxLength),
                                       static_cast<double> (p.minLength));

    const double h       = p.thickness;
    const double mu      = density * h;
    const double D       = (young * h * h * h) / (12.0 * (1.0 - kPoisson * kPoisson));
    const double tension = p.tension;
    const double sigma0  = p.damping01;
    const double sigma1  = 0.1 * sigma0;
    const double dt      = 1.0 / sampleRate;
    const double k2      = (kPi / length) * (kPi / length);

    // Grid size (same rule as the original, so the timbre is unchanged).
    const double alpha = 3.0 * (D / mu) * k2 * k2;
    const double beta  = -2.0 * (tension / mu) * k2;
    const double disc  = beta * beta + 16.0 * alpha * sampleRate * sampleRate;
    const double bound = std::sqrt (std::max (0.0, (std::sqrt (disc) - beta) / (2.0 * alpha)));
    const int grid = juce::jlimit (1, juce::jlimit (1, kMaxGrid, p.maxGridModes),
                                   static_cast<int> (bound) / 2);

    // Modes with equal m^2 + n^2 have identical coefficients. Because the strike and
    // pickup points coincide, each such set collapses into ONE resonator whose gain
    // is the sum of the squared mode shapes.
    std::array<double, kMaxGrid> sx {}, sy {};
    for (int i = 0; i < grid; ++i)
    {
        sx[i] = std::sin (kPi * (i + 1) * kStrikeX);
        sy[i] = std::sin (kPi * (i + 1) * kStrikeY);
    }

    std::array<double, 2 * kMaxGrid * kMaxGrid + 1> gain {};
    for (int m = 1; m <= grid; ++m)
        for (int n = 1; n <= grid; ++n)
        {
            const double shape = sx[m - 1] * sy[n - 1];
            gain[m * m + n * n] += shape * shape;
        }

    const double forceScale = (4.0 * dt * dt) / (mu * length * length);

    strikeSamples = juce::jmax (2, static_cast<int> (kStrikeSeconds * sampleRate));

    double peakBound = 0.0;    // worst-case output of a full-velocity strike
    int count = 0;
    for (int key = 2; key <= 2 * grid * grid; ++key)
    {
        if (gain[key] < 1.0e-20)    // no such mode, or strike point sits on a node
            continue;

        const double lap   = k2 * key;
        const double loss  = dt * (sigma0 + sigma1 * lap);
        const double inv   = 1.0 / (1.0 + loss);
        const double omega2 = (tension * lap + D * lap * lap) / mu;

        coeffCur[count]   = (2.0 - dt * dt * omega2) * inv;
        coeffPrev[count]  = (loss - 1.0) * inv;
        coeffForce[count] = forceScale * gain[key] * inv;

        // Bound this resonator's swing: by the pulse area for slow modes, and by
        // twice the static deflection for modes much faster than the strike.
        const double theta   = 2.0 * std::asin (std::min (1.0, 0.5 * dt * std::sqrt (omega2)));
        const double half    = std::sin (0.5 * theta);
        const double slow    = 0.5 * strikeSamples / std::max (1.0e-9, std::sin (theta));
        const double fast    = 2.0 / (4.0 * half * half);
        peakBound += coeffForce[count] * std::min (slow, fast);
        ++count;
    }

    // Pad with silent resonators up to a whole chunk.
    for (; count % kLanes != 0; ++count)
        coeffCur[count] = coeffPrev[count] = coeffForce[count] = 0.0;

    numResonators   = count;
    durationSamples = static_cast<int> (sampleRate);    // 1 s tail
    strikeForce     = juce::jlimit (0.0, 1.0, static_cast<double> (p.velocity));
    outputGain      = peakBound > 0.0 ? kPeakLevel / peakBound : 0.0;
    envelopeStep    = std::exp (-(5.0 + 5.0 * sigma0) * dt);

    reset();
}

void MembraneModel::reset() noexcept
{
    sampleIndex = 0;
    envelope = 1.0;
    state1.fill (0.0);
    state2.fill (0.0);
}

// Runs kLanes resonators over a whole block, keeping their state in registers.
void MembraneModel::processChunk (int first, const double* exc, double* mix, int num) noexcept
{
    double c1[kLanes], c2[kLanes], f[kLanes], y1[kLanes], y2[kLanes];

    for (int k = 0; k < kLanes; ++k)
    {
        c1[k] = coeffCur[first + k];
        c2[k] = coeffPrev[first + k];
        f[k]  = coeffForce[first + k];
        y1[k] = state1[first + k];
        y2[k] = state2[first + k];
    }

    for (int n = 0; n < num; ++n)
    {
        const double e = exc[n];
        double y[kLanes];

        for (int k = 0; k < kLanes; ++k)
        {
            y[k]  = c1[k] * y1[k] + c2[k] * y2[k] + f[k] * e;
            y2[k] = y1[k];
            y1[k] = y[k];
        }

        mix[n] += ((y[0] + y[4]) + (y[1] + y[5])) + ((y[2] + y[6]) + (y[3] + y[7]));
    }

    for (int k = 0; k < kLanes; ++k)
    {
        state1[first + k] = y1[k];
        state2[first + k] = y2[k];
    }
}

int MembraneModel::renderBlock (float* output, int numSamples) noexcept
{
    const int total = juce::jmax (0, std::min (numSamples, durationSamples - sampleIndex));

    for (int done = 0; done < total;)
    {
        const int num = std::min (kBlock, total - done);
        double exc[kBlock] {};
        double mix[kBlock] {};

        for (int n = 0; n < num && sampleIndex + n < strikeSamples; ++n)
        {
            const double phase = 2.0 * kPi * (sampleIndex + n) / strikeSamples;
            exc[n] = strikeForce * 0.5 * (1.0 - std::cos (phase));
        }

        for (int first = 0; first < numResonators; first += kLanes)
            processChunk (first, exc, mix, num);

        for (int n = 0; n < num; ++n)
        {
            output[done + n] += static_cast<float> (mix[n] * outputGain * envelope);
            envelope *= envelopeStep;
        }

        sampleIndex += num;
        done += num;
    }

    return total;
}
