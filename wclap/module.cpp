/*
    One of the Smartelectronix plugins as module.wasm: the original's processor, wrapped by the kit's plugin.cpp.
    SMARTELECTRONIX_HEADLESS leaves out the editor, which is ui.wasm (editor.cpp) or the kit's page.
*/

#include "PluginProcessor.h"

#include <wclap_juce/plugin.h>

#include <clap/plugin-features.h>

#include "frames.h"

#include <cmath>
#include <cstring>

#if SMARTELECTRONIX_SMEXOSCOPE
namespace
{
/** Sends what the scope draws: the audio only arrives here. */
struct Page final : wclap_juce::PageExtension
{
    void opened() override
    {
        sentRate = 0.0;
        sent.clear();
    }

    void update (juce::AudioProcessor& processor, const Sender& send) override
    {
        auto& scope = static_cast<SmexoscopeProcessor&> (processor);

        if (const auto rate = scope.getSampleRate(); rate > 0.0 && rate != sentRate)
        {
            send (kSampleRate, &rate, sizeof (rate));
            sentRate = rate;
        }

        const auto synced = scope.apvts.getRawParameterValue (SmexoscopeProcessor::PARAM_SYNC_DRAW)->load() > 0.5f;
        const auto& points = synced ? scope.getCopy() : scope.getPeaks();
        wave.resize (points.size());

        for (size_t i = 0; i < points.size(); ++i)
            wave[i] = (float) points[i].y;

        if (wave == sent)
            return;

        send (kWave, wave.data(), wave.size() * sizeof (float));
        sent = wave;
    }

    double sentRate = 0.0;
    std::vector<float> wave, sent;
};
} // namespace

std::unique_ptr<wclap_juce::PageExtension> wclap_juce::createPageExtension() { return std::make_unique<Page>(); }

#elif SMARTELECTRONIX_MADSHIFTA
namespace
{
/** Sends the note that the editor shows in place of the tune. */
struct Page final : wclap_juce::PageExtension
{
    void opened() override { sent = -2; }

    void update (juce::AudioProcessor& processor, const Sender& send) override
    {
        const juce::int32 note = static_cast<MadshiftaProcessor&> (processor).lastMidiNote.load();

        if (note != sent)
            send (kNote, &note, sizeof (note));

        sent = note;
    }

    juce::int32 sent = -2;
};
} // namespace

std::unique_ptr<wclap_juce::PageExtension> wclap_juce::createPageExtension() { return std::make_unique<Page>(); }

#elif SMARTELECTRONIX_CYANIDE2
namespace
{
/** Takes the curve that is drawn in the editor. It is a part of the state, but no parameter. */
struct Page final : wclap_juce::PageExtension
{
    void receive (juce::AudioProcessor& processor, std::uint8_t type, const void* payload, std::size_t size) override
    {
        std::array<SplinePoint, maxn> points {};
        const auto count = size / sizeof (SplinePoint);

        if (type != kPoints || size % sizeof (SplinePoint) != 0 || count < 2 || count > points.size())
            return;

        std::memcpy (points.data(), payload, size);

        for (const auto& p : points)
            if (! (p.x >= -0.001f && p.x <= 1.001f && p.y >= 0.0f && p.y <= 1.0f))
                return;

        auto& shaper = static_cast<Cyanide2Processor&> (processor).getShaper();
        shaper.SetData (points.data(), (long) count);
        shaper.updatedata();
        pageEditedState = true;
    }
};
} // namespace

std::unique_ptr<wclap_juce::PageExtension> wclap_juce::createPageExtension() { return std::make_unique<Page>(); }
#endif

namespace
{
/** The original's processor between two guards: one bad sample must not come out as a burst, or stay in a filter. On both sides, what isn't
    a finite number becomes 0 and the rest stays below 100 (+40 dBFS), below that nothing changes. plugin.cpp creates this one, see
    CMakeLists.txt. */
struct GuardedPlugin final : SMARTELECTRONIX_PROCESSOR
{
    using Base = SMARTELECTRONIX_PROCESSOR;
    using Base::processBlock;

    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) override
    {
        guard (buffer, getTotalNumInputChannels());
        Base::processBlock (buffer, midi);
        if (guard (buffer, getTotalNumOutputChannels()))
            reset(); // it would stay silent otherwise
    }

private:
    /** Returns whether a sample wasn't a finite number. */
    static bool guard (juce::AudioBuffer<float>& buffer, int numChannels)
    {
        auto notFinite = false;

        for (int channel = 0; channel < numChannels; ++channel)
        {
            auto* samples = buffer.getWritePointer (channel);

            for (int i = 0; i < buffer.getNumSamples(); ++i)
            {
                if (std::abs (samples[i]) < 100.0f)
                    continue;

                notFinite |= ! std::isfinite (samples[i]);
                samples[i] = std::isfinite (samples[i]) ? std::copysign (std::nextafter (100.0f, 0.0f), samples[i]) : 0.0f;
            }
        }

        return notFinite;
    }
};
} // namespace

juce::AudioProcessor* createGuardedPlugin() { return new GuardedPlugin(); }

const wclap_juce::PluginInfo& wclap_juce::getPluginInfo()
{
    static const char* const features[] = { SMARTELECTRONIX_FEATURES, CLAP_PLUGIN_FEATURE_STEREO, nullptr };

    // The original has no CLAP build
    static const PluginInfo info {
        "com.smartelectronix." SMARTELECTRONIX_FOLDER,
        JucePlugin_Name,
        JucePlugin_Manufacturer,
        "https://github.com/bdejong/smartelectronix",
        JucePlugin_VersionString,
        SMARTELECTRONIX_DESCRIPTION,
        features,
        SMARTELECTRONIX_WIDTH > 0 ? "/ui/index.html" : nullptr, // nullptr: the kit's page
        SMARTELECTRONIX_WIDTH,
        SMARTELECTRONIX_HEIGHT
    };

    return info;
}
