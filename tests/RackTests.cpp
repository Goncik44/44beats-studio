#include <juce_gui_basics/juce_gui_basics.h>
#include "ui/Channels.h"
#include "ui/DefaultKit.h"
#include "ui/RackView.h"

namespace
{
    int stepsSet (const Engine& engine)
    {
        int count = 0;

        for (int p = 0; p < Engine::numPatterns; ++p)
            for (int c = 0; c < Engine::defaultChannels; ++c)
                for (int s = 0; s < Engine::numSteps; ++s)
                    count += engine.getStep (p, c, s) ? 1 : 0;

        return count;
    }

    juce::Colour colourAt (juce::Component& view, juce::Point<int> point)
    {
        return view.createComponentSnapshot (view.getLocalBounds(), true, 1.0f).getPixelAt (point.x, point.y);
    }
}

struct RackTests : juce::UnitTest
{
    RackTests() : juce::UnitTest ("Rack") {}

    void runTest() override
    {
        beginTest ("left puts a step in the clicked channel and current pattern, right removes it");
        {
            Engine engine;
            RackView rack (engine);
            rack.setSize (912, RackView::preferredHeight);
            engine.setPattern (2);

            const auto cell = rack.cellBounds (3, 5).getCentre();
            rack.paintAt (cell, false);
            expect (engine.getStep (2, 3, 5));
            expectEquals (stepsSet (engine), 1);

            rack.paintAt (cell, true);
            expectEquals (stepsSet (engine), 0);
        }

        beginTest ("a click between cells or outside the grid does nothing");
        {
            Engine engine;
            RackView rack (engine);
            rack.setSize (912, RackView::preferredHeight);

            const auto a = rack.cellBounds (0, 3), b = rack.cellBounds (0, 4);
            rack.paintAt ({ (a.getRight() + b.getX()) / 2, a.getCentreY() }, false);
            rack.paintAt ({ 5000, 5000 }, false);
            rack.paintAt ({ -10, -10 }, false);
            expectEquals (stepsSet (engine), 0);
        }

        beginTest ("a fast drag fills every cell it passes");
        {
            Engine engine;
            RackView rack (engine);
            rack.setSize (912, RackView::preferredHeight);

            rack.drag (rack.cellBounds (1, 0).getCentre(), rack.cellBounds (1, 7).getCentre(), false);
            expectEquals (stepsSet (engine), 8);

            for (int step = 0; step < 8; ++step)
                expect (engine.getStep (0, 1, step));
        }

        beginTest ("cells stay apart and inside the view in the smallest window");
        {
            Engine engine;
            RackView rack (engine);
            rack.setSize (672, RackView::preferredHeight);   // beside the browser at 960 wide
            juce::RectangleList<int> used;

            for (int c = 0; c < Engine::defaultChannels; ++c)
                for (int s = 0; s < Engine::numSteps; ++s)
                {
                    const auto cell = rack.cellBounds (c, s);
                    expect (cell.getWidth() >= 24 && rack.getLocalBounds().contains (cell));
                    expect (! used.intersectsRectangle (cell));
                    used.add (cell);
                }

            for (auto* child : rack.getChildren())
                expect (! used.intersectsRectangle (child->getBounds()));
        }

        beginTest ("the grid shows the steps of the chosen pattern");
        {
            Engine engine;
            RackView rack (engine);
            rack.setSize (912, RackView::preferredHeight);
            engine.setStep (1, 0, 2, true);

            const auto centre = rack.cellBounds (0, 2).getCentre();
            expect (colourAt (rack, centre) != channelInfo (0).colour);
            engine.setPattern (1);
            expect (colourAt (rack, centre) == channelInfo (0).colour);
        }

        beginTest ("putting a step on a channel with no sound is reported");
        {
            Engine engine;
            RackView rack (engine);
            rack.setSize (912, RackView::preferredHeight);
            int reported = -1;
            rack.onSilentChannel = [&reported] (int channel) { reported = channel; };

            rack.paintAt (rack.cellBounds (4, 0).getCentre(), false);
            expectEquals (reported, 4);
        }
    }
};

static RackTests rackTests;

struct DefaultKitTests : juce::UnitTest
{
    DefaultKitTests() : juce::UnitTest ("Default kit") {}

    void runTest() override
    {
        const auto folder = juce::File::createTempFile ("kit");
        folder.createDirectory();

        beginTest ("without the drum packs every channel starts empty");
        {
            for (const auto& file : defaultKit (folder))
                expect (file == juce::File());
        }

        beginTest ("with the hard-trap pack four channels get a sound");
        {
            const auto pack = folder.getChildFile ("free-drum-samples/drum-samples/01-hard-trap");

            for (const auto* path : { "kicks/hard-kick-01.wav", "claps/clap-01.wav",
                                      "hi-hats/hi-hat-closed-01.wav", "808s/808-bass-sub.wav" })
                expect (pack.getChildFile (path).create().wasOk());

            const auto kit = defaultKit (folder);

            for (int channel = 0; channel < 4; ++channel)
                expect (kit[(size_t) channel].existsAsFile());

            expect (kit[4] == juce::File());
        }

        folder.deleteRecursively();
    }
};

static DefaultKitTests defaultKitTests;
