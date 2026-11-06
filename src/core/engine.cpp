#include "core/engine.h"

#include <algorithm>
#include <cmath>

namespace syd
{
bool Engine::prepare (double hostSampleRate, int maxBlockSize)
{
    prepared = false;
    maxBlock = std::max (maxBlockSize, 1);
    for (int c = 0; c < 2; ++c)
        if (! rates[c].prepare (hostSampleRate) || ! adcs[c].prepare (hostSampleRate, maxBlock)
            || ! microDown[c].prepare (hostSampleRate, DacModel::droopDelay))
            return false;
    for (auto& dac : dacs)
        dac.prepare();

    const auto islandMax = static_cast<std::size_t> (
        std::max ({ rates[0].maxIslandSamples (maxBlock), adcs[0].maxIslandSamples (maxBlock), maxBlock }));
    const auto hostMax = static_cast<std::size_t> (std::max ({ rates[0].maxHostSamples (static_cast<int> (islandMax)),
                                                               microDown[0].maxHostSamples (static_cast<int> (islandMax)),
                                                               maxBlock }));
    for (int c = 0; c < 2; ++c)
    {
        hostIn[c].assign (static_cast<std::size_t> (maxBlock), 0.0);
        hostOut[c].assign (hostMax, 0.0);
        islandIn[c].assign (islandMax, 0.0);
        islandOut[c].assign (islandMax, 0.0);
        inWords[c].assign (islandMax, 0);
        outWords[c].assign (islandMax, 0);
    }
    volumeWords.assign (islandMax, 0);
    prepared = true;
    setHardware (hw);
    reset();
    return true;
}

void Engine::resetConverters() noexcept
{
    for (int c = 0; c < 2; ++c)
    {
        rates[c].reset();
        adcs[c].reset (seed, c);
        dacs[c].reset();
        microDown[c].reset();
    }
}

void Engine::reset() noexcept
{
    resetConverters();
    volumeRamp.reset(); // a patch load fades the master volume word out; it ramps back in
    island.reset (seed);
    islandCount = 0;
}

void Engine::setHardware (const Hardware& h) noexcept
{
    const bool modeChanged = h.micro != hw.micro;
    hw = h;
    hw.masterVolume = std::clamp (hw.masterVolume, 0, 127);
    for (int c = 0; c < 2; ++c)
    {
        adcs[c].setNoise (hw.adcNoise);
        dacs[c].setDroop (hw.dryDroop);
        dacs[c].setMasterVolume (hw.masterVolume);
    }
    volumeRamp.setVolume (hw.masterVolume);
    if (modeChanged)
        resetConverters();
}

int Engine::latencySamples (bool micro) const noexcept
{
    if (! prepared)
        return 0;
    return micro ? adcs[0].latencySamples() + microDown[0].design().delayDown : rates[0].latencySamples();
}

Engine::Word Engine::convertInput (double x) noexcept
{
    if (std::isnan (x))
        return 0;
    return dsp24::toWord (std::clamp (x, -2.0, 2.0));
}

void Engine::handleMidi (const uint8_t* data, int size) noexcept
{
    if (data == nullptr || size < 1)
        return;
    const int status = data[0] & 0xf0;
    const int d1 = size > 1 ? data[1] & 0x7f : 0;
    const int d2 = size > 2 ? data[2] & 0x7f : 0;
    switch (status)
    {
        case 0x90:
            if (d2 > 0)
                island.noteOn (d1);
            else
                island.noteOff (d1);
            break;
        case 0x80: island.noteOff (d1); break;
        case 0xe0: island.pitchBend (d1 | (d2 << 7)); break;
        case 0xb0:
            // As the Nord: CC 64 is the sustain pedal,
            // down for any value above 0; CC 123 releases every voice. CC 121 (reset
            // controllers: only CC-assigned parameters, preset.cpp) does not touch the voices;
            // poly aftertouch is ignored. CC 120 (all sound off) acts as CC 123: a deliberate
            // deviation (the Nord ignores it) so that a host that sends only 120 on stop does
            // not leave notes hanging.
            if (d1 == 64)
                island.sustain (d2 != 0);
            else if (d1 == 123 || d1 == 120)
                island.allNotesOff();
            break;
        default: break;
    }
}

void Engine::process (const float* inL, const float* inR, float* outL, float* outR, int numSamples) noexcept
{
    if (! prepared)
    {
        for (int i = 0; i < numSamples; ++i)
            outL[i] = outR[i] = 0.0f;
        return;
    }
    for (int done = 0; done < numSamples;)
    {
        const int n = std::min (maxBlock, numSamples - done);
        processChunk (inL != nullptr ? inL + done : nullptr, inR != nullptr ? inR + done : nullptr, outL + done,
                      outR + done, n);
        done += n;
    }
}

void Engine::processChunk (const float* inL, const float* inR, float* outL, float* outR, int n) noexcept
{
    // Read the whole input before writing any output: the buffers may alias.
    const float* in[2] = { inL, inR };
    for (int c = 0; c < 2; ++c)
        for (int i = 0; i < n; ++i)
            hostIn[c][static_cast<std::size_t> (i)] = in[c] != nullptr ? static_cast<double> (in[c][i]) : 0.0;

    int k = 0;
    for (int c = 0; c < 2; ++c)
    {
        if (hw.micro)
        {
            k = adcs[c].process (hostIn[c].data(), n, inWords[c].data());
            inputClips += adcs[c].takeClips();
            continue;
        }
        k = rates[c].toIsland (hostIn[c].data(), n, islandIn[c].data());
        for (int i = 0; i < k; ++i)
        {
            const Word w = convertInput (islandIn[c][static_cast<std::size_t> (i)]);
            inWords[c][static_cast<std::size_t> (i)] = w;
            inputClips += (w == dsp24::wordMax || w == dsp24::wordMin) ? 1 : 0;
        }
    }

    if (islandBypass)
        for (int c = 0; c < 2; ++c)
            std::copy (inWords[c].begin(), inWords[c].begin() + k, outWords[c].begin());
    else
    {
        island.process (inWords[0].data(), inWords[1].data(), outWords[0].data(), outWords[1].data(), k);
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < k; ++i)
            {
                const Word w = outWords[c][static_cast<std::size_t> (i)];
                busClips += (w == dsp24::wordMax || w == dsp24::wordMin) ? 1 : 0;
            }
    }
    islandCount += k;

    // Master volume word per island sample: the ramp runs in both modes, so a switch to
    // Micro continues from where it is; only Micro applies it.
    for (int i = 0; i < k; ++i)
        volumeWords[static_cast<std::size_t> (i)] = volumeRamp.next();

    for (int c = 0; c < 2; ++c)
    {
        // Exactly n host outputs: output i needs island samples up to floor(i up / down),
        // which need host inputs up to i. In Micro mode ADC
        // sample j gives island samples 2j and 2j + 1 at once, which only makes the second
        // one early.
        if (hw.micro)
        {
            dacs[c].process (outWords[c].data(), k, islandOut[c].data(), volumeWords.data());
            microDown[c].toHostBlock (islandOut[c].data(), k, hostOut[c].data(), n);
            continue;
        }
        for (int i = 0; i < k; ++i)
            islandOut[c][static_cast<std::size_t> (i)] = dsp24::fromWord (outWords[c][static_cast<std::size_t> (i)]);
        rates[c].toHostBlock (islandOut[c].data(), k, hostOut[c].data(), n);
    }
    for (int i = 0; i < n; ++i)
    {
        outL[i] = static_cast<float> (hostOut[0][static_cast<std::size_t> (i)]);
        if (outR != outL)
            outR[i] = static_cast<float> (hostOut[1][static_cast<std::size_t> (i)]);
    }
}
} // namespace syd
