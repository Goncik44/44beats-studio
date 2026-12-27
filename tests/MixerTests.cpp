#include <juce_gui_basics/juce_gui_basics.h>
#include "ui/MixerView.h"

struct MixerTests : juce::UnitTest
{
    MixerTests() : juce::UnitTest ("Mixer view") {}

    static bool anyTakesKeyboard (const juce::Component& component)
    {
        for (const auto* child : component.getChildren())
            if (child->getWantsKeyboardFocus() || anyTakesKeyboard (*child))
                return true;

        return false;
    }

    void runTest() override
    {
        Engine engine;
        ChannelList channels (engine);
        engine.setVolume (0, 0.8f);
        engine.setFilter (1, 0.4f);
        engine.setEffect (2, Effect::echo, true);
        engine.setMasterVolume (0.7f);
        MixerView mixer (engine, channels);
        mixer.setSize (900, 320);

        beginTest ("a strip for every channel, showing what the engine has");
        {
            expectEquals (mixer.numStrips(), 5);
            expectWithinAbsoluteError (mixer.fader (0).getValue(), 80.0, 0.001);
            expectWithinAbsoluteError (mixer.filter (1).getValue(), 0.4, 0.001);
            expect (mixer.effect (2, Effect::echo).getToggleState());
            expect (! mixer.effect (2, Effect::drive).getToggleState());
            expectWithinAbsoluteError (mixer.masterFader().getValue(), 70.0, 0.001);
            expect (mixer.limiter().getToggleState());
        }

        beginTest ("moving a control changes the engine and says so");
        {
            int edits = 0;
            mixer.onEdit = [&edits] { ++edits; };
            mixer.fader (3).setValue (25.0, juce::sendNotificationSync);
            mixer.filter (3).setValue (0.5, juce::sendNotificationSync);
            mixer.effect (3, Effect::drive).setToggleState (true, juce::sendNotificationSync);
            mixer.effect (3, Effect::reverb).setToggleState (true, juce::sendNotificationSync);
            mixer.masterFader().setValue (40.0, juce::sendNotificationSync);
            mixer.limiter().setToggleState (false, juce::sendNotificationSync);
            expectWithinAbsoluteError (engine.getVolume (3), 0.25f, 0.001f);
            expectWithinAbsoluteError (engine.getFilter (3), 0.5f, 0.001f);
            expect (engine.hasEffect (3, Effect::drive) && engine.hasEffect (3, Effect::reverb));
            expectWithinAbsoluteError (engine.getMasterVolume(), 0.4f, 0.001f);
            expect (! engine.getLimiter());
            expectEquals (edits, 6);
            mixer.onEdit = nullptr;
        }

        beginTest ("changes made elsewhere show after sync, without being written back");
        {
            int edits = 0;
            mixer.onEdit = [&edits] { ++edits; };
            engine.setVolume (0, 0.333f);
            engine.setEffect (0, Effect::sidechain, false);
            engine.setEffect (4, Effect::sidechain, true);
            mixer.sync();
            expectWithinAbsoluteError (mixer.fader (0).getValue(), 33.0, 0.001);
            expectWithinAbsoluteError (engine.getVolume (0), 0.333f, 0.0001f);
            expect (mixer.effect (4, Effect::sidechain).getToggleState());
            expectEquals (edits, 0);
            mixer.onEdit = nullptr;
        }

        beginTest ("the sidechain source has no sidechain switch of its own");
        {
            expect (! mixer.effect (0, Effect::sidechain).isEnabled());
            expect (mixer.effect (1, Effect::sidechain).isEnabled());
            channels.remove (0);
            mixer.rebuild();
            expectEquals (mixer.numStrips(), 4);
            expect (! mixer.effect (0, Effect::sidechain).isEnabled());
            expect (mixer.effect (1, Effect::sidechain).isEnabled());
            channels.add();
            mixer.rebuild();
            expectEquals (mixer.numStrips(), 5);
        }

        beginTest ("the wheel scrolls instead of moving faders, and nothing takes the keyboard");
        {
            for (int i = 0; i < mixer.numStrips(); ++i)
                expect (! mixer.fader (i).isScrollWheelEnabled() && ! mixer.filter (i).isScrollWheelEnabled());

            expect (! mixer.masterFader().isScrollWheelEnabled());
            expect (! anyTakesKeyboard (mixer));
        }

        beginTest ("faders have room to move in the smallest window");
        {
            mixer.setSize (480, 300);
            expectGreaterThan (mixer.fader (0).getHeight(), 70);
        }
    }
};

static MixerTests mixerTests;
