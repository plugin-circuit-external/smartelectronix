/*
    The editor of one of the Smartelectronix plugins as ui.wasm: the original's, on the original's processor, which gets no audio
    here. The kit's bridge carries parameters and state between it and the module, frames.h has the rest.

    The exports at the end are called from webclap-ui.js.
*/

#include <emscripten.h>

#include <wclap_juce/editor.h>
#include <wclap_juce/editor_bridge.h>

#include "PluginProcessor.h"

#include "WebFonts.h"
#include "frames.h"

#include <cstring>
#include <utility>
#include <vector>

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();

EM_JS (void, wclap_js_send, (const void* data, int size), {
    const host = Module["webclapHost"];
    if (host && host.send) host.send (HEAPU8.slice (data, data + size));
});

namespace
{
struct App
{
    std::unique_ptr<juce::ScopedJuceInitialiser_GUI> juce;
    std::unique_ptr<juce::AudioProcessor> processor;
    std::unique_ptr<juce::webclap::ProcessorBridge> bridge;
    std::unique_ptr<juce::AudioProcessorEditor> editor;
    juce::Point<int> size;
};

App* app = nullptr;

void sendToHost (const void* data, size_t size) { wclap_js_send (data, (int) size); }

#if SMARTELECTRONIX_SMEXOSCOPE
/** The skin is no parameter, and the editor only reads it when it opens. A double click changes it. */
struct Extras
{
    explicit Extras (juce::AudioProcessor& p) : scope (static_cast<SmexoscopeProcessor&> (p)), dark (scope.useDarkSkin) {}

    void receive (juce::uint8 type, const juce::uint8* data, size_t size)
    {
        if (type == kSampleRate && size == sizeof (double))
        {
            double rate = 0.0;
            std::memcpy (&rate, data, sizeof (rate));

            if (rate >= 1000.0 && rate <= 1.0e6)
            {
                scope.setRateAndBufferSizeDetails (rate, 512);
                scope.prepareToPlay (rate, 512);
            }
        }

        // Nothing else writes the points here, and the editor reads one of the two
        for (auto* points : { &scope.getPeaks(), &scope.getCopy() })
            if (type == kWave && size == points->size() * sizeof (float))
                for (size_t i = 0; i < points->size(); ++i)
                {
                    float y = 0.0f;
                    std::memcpy (&y, data + i * sizeof (y), sizeof (y));
                    const_cast<CPoint&> ((*points)[i]).y = y;
                }
    }

    void loaded()
    {
        if (scope.useDarkSkin == std::exchange (dark, scope.useDarkSkin))
            return;

        // The skin the editor doesn't show, so its double click brings the new one
        const auto now = juce::Time::getCurrentTime();
        app->editor->mouseDown ({ juce::Desktop::getInstance().getMainMouseSource(), {}, {}, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                                  app->editor.get(), app->editor.get(), now, {}, now, 2, false });
    }

    void frame()
    {
        if (scope.useDarkSkin != dark)
            scope.updateHostDisplay (juce::AudioProcessorListener::ChangeDetails().withNonParameterStateChanged (true));

        dark = scope.useDarkSkin;
    }

    SmexoscopeProcessor& scope;
    bool dark;
};
#elif SMARTELECTRONIX_MADSHIFTA
struct Extras
{
    explicit Extras (juce::AudioProcessor& p) : processor (static_cast<MadshiftaProcessor&> (p)) {}

    void receive (juce::uint8 type, const juce::uint8* data, size_t size)
    {
        if (juce::int32 note = -1; type == kNote && size == sizeof (note))
        {
            std::memcpy (&note, data, sizeof (note));
            processor.lastMidiNote = note;
            app->editor->repaint(); // it only does so itself while a note is held
        }
    }

    void loaded() {}
    void frame() {}

    MadshiftaProcessor& processor;
};
#elif SMARTELECTRONIX_CYANIDE2
/** The curve is no parameter: tells the module when it is edited. */
struct Extras
{
    explicit Extras (juce::AudioProcessor& p) : shaper (static_cast<Cyanide2Processor&> (p).getShaper()) { known = get(); }

    std::vector<SplinePoint> get()
    {
        std::vector<SplinePoint> points ((size_t) shaper.GetNPoints());
        shaper.GetData (points.data());
        return points;
    }

    void receive (juce::uint8, const juce::uint8*, size_t) {}

    void loaded()
    {
        known = get();
        app->editor->repaint(); // it only follows the parameters
    }

    void frame()
    {
        auto points = get();

        if (points.size() == known.size() && std::memcmp (points.data(), known.data(), points.size() * sizeof (SplinePoint)) == 0)
            return;

        known = std::move (points);
        app->bridge->sendPluginFrame (kPoints, known.data(), known.size() * sizeof (SplinePoint));
    }

    CShaper& shaper;
    std::vector<SplinePoint> known;
};
#elif SMARTELECTRONIX_H2O
/** The editor shows the compressor's values, which processBlock sets. */
struct Extras
{
    explicit Extras (juce::AudioProcessor& p) : processor (p) {}

    void receive (juce::uint8, const juce::uint8*, size_t) {}
    void loaded() {}

    void frame()
    {
        juce::AudioBuffer<float> silence (2, 1);
        juce::MidiBuffer midi;
        silence.clear();
        processor.processBlock (silence, midi);
    }

    juce::AudioProcessor& processor;
};
#else
struct Extras
{
    explicit Extras (juce::AudioProcessor&) {}

    void receive (juce::uint8, const juce::uint8*, size_t) {}
    void loaded() {}
    void frame() {}
};
#endif

std::unique_ptr<Extras> extras;

void reportSize()
{
    if (const juce::Point size { app->editor->getWidth(), app->editor->getHeight() }; size != app->size)
    {
        app->size = size;
        app->bridge->sendResize (size.x, size.y);
    }
}
} // namespace

extern "C"
{
EMSCRIPTEN_KEEPALIVE void wclap_ui_set_screen (int width, int height)
{
    juce::webclap::setScreenSize (width, height);
}

EMSCRIPTEN_KEEPALIVE int wclap_ui_init (double pixelRatio)
{
    if (app != nullptr)
        return 1;

    app = new App();

    juce::webclap::registerFont (WebFonts::LiberationSansRegular_ttf, (size_t) WebFonts::LiberationSansRegular_ttfSize, true);
    juce::webclap::registerFont (WebFonts::LiberationSansBold_ttf, (size_t) WebFonts::LiberationSansBold_ttfSize);
    juce::webclap::setDesktop (16, 16, pixelRatio);

    app->juce = std::make_unique<juce::ScopedJuceInitialiser_GUI>();

    app->processor.reset (createPluginFilter());
    extras = std::make_unique<Extras> (*app->processor);
    app->bridge = std::make_unique<juce::webclap::ProcessorBridge> (*app->processor, sendToHost);
    app->bridge->onPluginFrame = [] (juce::uint8 type, const juce::uint8* data, size_t size) { extras->receive (type, data, size); };
    app->bridge->onRemoteState = [] { extras->loaded(); };
    app->editor.reset (app->processor->createEditorIfNeeded());

   #if SMARTELECTRONIX_BOUNCY || SMARTELECTRONIX_CRAZYIVAN || SMARTELECTRONIX_ONEPINGONLY
    app->editor->setResizable (true, true); // JUCE's generic editor: with a corner to drag, the page has no window frame
   #endif

    app->editor->setTopLeftPosition (0, 0);
    juce::webclap::setDesktop (app->editor->getWidth(), app->editor->getHeight(), pixelRatio);
    app->editor->addToDesktop (0);
    app->editor->setVisible (true);
    reportSize();
    app->bridge->sendHello();
    return 1;
}

/** Returns the number of dirty rectangles to copy to the canvas. */
EMSCRIPTEN_KEEPALIVE int wclap_ui_frame (double timeMs)
{
    if (app == nullptr)
        return 0;

    extras->frame();

    const auto changed = juce::webclap::tick (timeMs);
    app->bridge->flush();
    reportSize();
    return changed ? (int) juce::webclap::getDirtyRects().size() : 0;
}

EMSCRIPTEN_KEEPALIVE void wclap_ui_set_desktop (int width, int height, double pixelRatio)
{
    juce::webclap::setDesktop (width, height, pixelRatio);
}

EMSCRIPTEN_KEEPALIVE const uint8_t* wclap_ui_framebuffer() { return juce::webclap::getFramebuffer(); }
EMSCRIPTEN_KEEPALIVE int wclap_ui_framebuffer_width()      { return juce::webclap::getFramebufferWidth(); }
EMSCRIPTEN_KEEPALIVE int wclap_ui_framebuffer_height()     { return juce::webclap::getFramebufferHeight(); }

/** x, y, width, height per rectangle, physical pixels. */
EMSCRIPTEN_KEEPALIVE const int* wclap_ui_dirty_rects()
{
    return reinterpret_cast<const int*> (juce::webclap::getDirtyRects().data());
}

EMSCRIPTEN_KEEPALIVE void wclap_ui_mouse (int type, float x, float y, int buttons, int modifiers)
{
    juce::webclap::mouse ((juce::webclap::MouseEventType) type, x, y, buttons, modifiers);
}

EMSCRIPTEN_KEEPALIVE int wclap_ui_wheel (float x, float y, float deltaX, float deltaY, int isSmooth, int modifiers)
{
    return juce::webclap::wheel (x, y, deltaX, deltaY, isSmooth != 0, modifiers) ? 1 : 0;
}

EMSCRIPTEN_KEEPALIVE int wclap_ui_key (int isDown, int keyCode, int textCharacter, int modifiers)
{
    return juce::webclap::key (isDown != 0, keyCode, (juce::juce_wchar) textCharacter, modifiers) ? 1 : 0;
}

EMSCRIPTEN_KEEPALIVE void wclap_ui_focus (int hasFocus) { juce::webclap::focus (hasFocus != 0); }

EMSCRIPTEN_KEEPALIVE void wclap_ui_clipboard (const char* utf8)
{
    juce::webclap::setClipboardText (juce::String::fromUTF8 (utf8));
}

/** A protocol frame from the DSP side (relayed by the host). */
EMSCRIPTEN_KEEPALIVE void wclap_ui_receive (const uint8_t* data, int size)
{
    if (app != nullptr)
        app->bridge->receive (data, (size_t) size);
}

/** Parameter list as JSON, for test hosts that have no DSP module to ask. Not part of the protocol. */
EMSCRIPTEN_KEEPALIVE const char* wclap_ui_describe()
{
    static std::string json;

    if (app == nullptr)
        return "[]";

    juce::Array<juce::var> list;

    for (auto* parameter : app->processor->getParameters())
    {
        auto* object = new juce::DynamicObject();
        object->setProperty ("id", (juce::int64) juce::webclap::ProcessorBridge::clapIdFor (*parameter));
        object->setProperty ("name", parameter->getName (64));
        object->setProperty ("value", parameter->getValue());
        object->setProperty ("text", parameter->getCurrentValueAsText());
        list.add (juce::var (object));
    }

    json = juce::JSON::toString (juce::var (list), true).toStdString();
    return json.c_str();
}

/** Display text for a normalised value, for the same test hosts. */
EMSCRIPTEN_KEEPALIVE const char* wclap_ui_value_text (uint32_t clapId, double value)
{
    static std::string text;

    if (app == nullptr)
        return "";

    if (auto* parameter = app->bridge->findParameter (clapId))
        text = parameter->getText ((float) value, 32).toStdString();
    else
        text.clear();

    return text.c_str();
}
}
