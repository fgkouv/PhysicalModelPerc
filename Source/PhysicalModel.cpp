#include "PhysicalModel.h"

MembraneModel::MembraneModel(const Params& p)
    : sampleRate(p.sampleRate > 0.0 ? p.sampleRate : 44100.0)
{
    const double volDens = (p.materialId == 1) ? 3050.0 : 10050.0;
    const double youngModulus = juce::jmap(static_cast<double>(p.stiffness01), 0.0, 1.0, 1e9, 1e11);

    const double noteClamped = juce::jlimit(21.0, 108.0, static_cast<double>(p.midiNote));
    const double length = juce::jmap(noteClamped, 21.0, 108.0,
                                     static_cast<double>(p.minLength),
                                     static_cast<double>(p.maxLength));

    const double h = static_cast<double>(p.thickness);
    const double mu = volDens * h;
    const double flexuralRigidity = (youngModulus * h * h * h) / (12.0 * (1.0 - kPoisson * kPoisson));

    const double sigma0 = static_cast<double>(p.damping01);
    const double sigma1 = 0.1 * sigma0;
    const double dt = 1.0 / sampleRate;
    const double dt2 = dt * dt;

    const double alpha = (flexuralRigidity / mu) * (3.0 * std::pow(kPi / length, 4));
    const double beta = -(static_cast<double>(p.tension) / mu) * (2.0 * std::pow(kPi / length, 2));
    const double gamma = -4.0 * sampleRate * sampleRate;
    const double delta = std::max(0.0, beta * beta - 4.0 * alpha * gamma);

    const double modeBound = std::sqrt(std::max(0.0, (std::sqrt(delta) - beta) / (2.0 * alpha)));
    numModes1D = juce::jlimit(1, p.maxGridModes, static_cast<int>(modeBound) / 2);

    gammaLoss = 5.0 + 5.0 * sigma0;
    durationSamples = static_cast<int>(sampleRate); // 1s tail
    strikeSamples = juce::jmax(1, static_cast<int>(0.005 * sampleRate));

    const int totalModes = numModes1D * numModes1D;
    coeffCur.resize(totalModes);
    coeffPrev.resize(totalModes);
    coeffForce.resize(totalModes);
    spatial.resize(totalModes);
    state1.assign(totalModes, 0.0);
    state2.assign(totalModes, 0.0);

    excitation.resize(strikeSamples);
    for (int i = 0; i < strikeSamples; ++i)
    {
        const double t = static_cast<double>(i) / sampleRate;
        excitation[i] = 5.0 * (1.0 - std::cos((kPi / 200.0) * t));
    }

    const double x0 = 0.2;
    const double y0 = 0.7;
    const double forceScale = (4.0 * dt2) / (mu * length * length);

    int idx = 0;
    for (int m = 1; m <= numModes1D; ++m)
    {
        for (int n = 1; n <= numModes1D; ++n)
        {
            const double laplacian = std::pow(kPi * m / length, 2) + std::pow(kPi * n / length, 2);
            const double shape = std::sin(kPi * m * (x0 / length)) * std::sin(kPi * n * (y0 / length));
            const double denom = 1.0 + dt * (sigma0 + sigma1 * laplacian);

            spatial[idx] = shape;
            coeffCur[idx] = (2.0 - dt2 * ((p.tension * laplacian + flexuralRigidity * laplacian * laplacian) / mu)) / denom;
            coeffPrev[idx] = (-1.0 + dt * (sigma0 + sigma1 * laplacian)) / denom;
            coeffForce[idx] = (forceScale * shape) / denom;
            ++idx;
        }
    }
}

void MembraneModel::reset()
{
    sampleIndex = 0;
    std::fill(state1.begin(), state1.end(), 0.0);
    std::fill(state2.begin(), state2.end(), 0.0);
}

float MembraneModel::renderSample()
{
    const int totalModes = static_cast<int>(state1.size());
    double sum = 0.0;

    if (sampleIndex >= 2)
    {
        const double exc = (sampleIndex < strikeSamples) ? excitation[sampleIndex] : 0.0;
        for (int i = 0; i < totalModes; ++i)
        {
            const double nextState = coeffCur[i] * state1[i]
                                   + coeffPrev[i] * state2[i]
                                   + coeffForce[i] * exc;
            state2[i] = state1[i];
            state1[i] = nextState;
            sum += spatial[i] * nextState;
        }
    }

    const double env = std::exp(-gammaLoss * static_cast<double>(sampleIndex) / sampleRate);
    ++sampleIndex;

    const double scaled = std::tanh(sum * 1e12) * env * ampFactor;
    
    // Protect from over-amplifying
    // TODO: avoid clipping!
    return juce::jlimit(-1.f, 1.f, static_cast<float>(scaled));
}
