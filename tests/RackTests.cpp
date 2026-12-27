#include <juce_gui_basics/juce_gui_basics.h>
#include "model/ChannelList.h"
#include "ui/DefaultKit.h"
#include "ui/RackView.h"
#include <set>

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
            ChannelList channels (engine);
            RackView rack (engine, channels);
            rack.setSize (912, rack.preferredHeight());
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
            ChannelList channels (engine);
            RackView rack (engine, channels);
            rack.setSize (912, rack.preferredHeight());

            const auto a = rack.cellBounds (0, 3), b = rack.cellBounds (0, 4);
            rack.paintAt ({ (a.getRight() + b.getX()) / 2, a.getCentreY() }, false);
            rack.paintAt ({ 5000, 5000 }, false);
            rack.paintAt ({ -10, -10 }, false);
            expectEquals (stepsSet (engine), 0);
        }

        beginTest ("a fast drag fills every cell it passes");
        {
            Engine engine;
            ChannelList channels (engine);
            RackView rack (engine, channels);
            rack.setSize (912, rack.preferredHeight());

            rack.drag (rack.cellBounds (1, 0).getCentre(), rack.cellBounds (1, 7).getCentre(), false);
            expectEquals (stepsSet (engine), 8);

            for (int step = 0; step < 8; ++step)
                expect (engine.getStep (0, 1, step));
        }

        beginTest ("cells stay apart and inside the view in the smallest window");
        {
            Engine engine;
            ChannelList channels (engine);
            RackView rack (engine, channels);
            rack.setSize (672, rack.preferredHeight());   // beside the browser at 960 wide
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
            ChannelList channels (engine);
            RackView rack (engine, channels);
            rack.setSize (912, rack.preferredHeight());
            engine.setStep (1, 0, 2, true);

            const auto centre = rack.cellBounds (0, 2).getCentre();
            expect (colourAt (rack, centre) != juce::Colour (channels[0].colour));
            engine.setPattern (1);
            expect (colourAt (rack, centre) == juce::Colour (channels[0].colour));
        }

        beginTest ("putting a step on a channel with no sound is reported");
        {
            Engine engine;
            ChannelList channels (engine);
            RackView rack (engine, channels);
            rack.setSize (912, rack.preferredHeight());
            int reported = -1;
            rack.onSilentChannel = [&reported] (int channel) { reported = channel; };

            rack.paintAt (rack.cellBounds (4, 0).getCentre(), false);
            expectEquals (reported, 4);
        }
    }
};

static RackTests rackTests;

struct ChannelListTests : juce::UnitTest
{
    ChannelListTests() : juce::UnitTest ("Channel list") {}

    void runTest() override
    {
        beginTest ("five channels to start with, set up in the engine");
        {
            Engine engine;
            ChannelList channels (engine);
            expectEquals (channels.size(), 5);
            expectEquals (channels[0].name, juce::String ("Kick"));
            expectEquals (channels[3].name, juce::String ("808"));
            expectWithinAbsoluteError (engine.getVolume (0), 0.8f, 0.001f);
            expect (engine.getCutsItself (3) && ! engine.getCutsItself (0));
        }

        beginTest ("channels can be added up to sixteen");
        {
            Engine engine;
            ChannelList channels (engine);

            for (int i = 5; i < 16; ++i)
                expectEquals (channels.add(), i);

            expectEquals (channels.add(), -1);
            expectEquals (channels.size(), 16);

            std::set<int> slots;
            for (const auto& strip : channels.strips())
                slots.insert (strip.slot);
            expectEquals ((int) slots.size(), 16);
        }

        beginTest ("a removed channel leaves nothing behind for the next one");
        {
            Engine engine;
            ChannelList channels (engine);
            auto sample = std::make_shared<Sample>();
            sample->sampleRate = 48000;
            sample->audio.setSize (1, 8);
            engine.setSample (1, sample);
            engine.setStep (2, 1, 3, true);

            expect (channels.remove (1));
            expectEquals (channels.size(), 4);
            expectEquals (channels.indexOfSlot (1), -1);
            expectEquals (channels[1].name, juce::String ("Hi-hat"));
            expect (! engine.hasSample (1) && ! engine.getStep (2, 1, 3));

            const int added = channels.add();
            expectEquals (channels[added].slot, 1);
            expect (! engine.hasSample (1));
        }

        beginTest ("the last channel stays");
        {
            Engine engine;
            ChannelList channels (engine);

            while (channels.size() > 1)
                expect (channels.remove (0));

            expect (! channels.remove (0));
            expect (! channels.remove (7));
            expectEquals (channels.size(), 1);
        }

        beginTest ("an added channel is named after its sound, a starting one keeps its name");
        {
            Engine engine;
            ChannelList channels (engine);
            const int added = channels.add();
            const auto file = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("open-hat 3.wav");

            expectEquals (channels[added].name, juce::String ("Nowy"));
            channels.setSound (added, file);
            channels.setSound (0, file);
            expectEquals (channels[added].name, juce::String ("open-hat 3"));
            expectEquals (channels[0].name, juce::String ("Kick"));
            expect (channels[0].sound == file);
        }
    }
};

static ChannelListTests channelListTests;

struct RackChannelTests : juce::UnitTest
{
    RackChannelTests() : juce::UnitTest ("Rack channels") {}

    void runTest() override
    {
        beginTest ("a row for every channel and one to add, growing and shrinking with the list");
        {
            Engine engine;
            ChannelList channels (engine);
            RackView rack (engine, channels);
            expectEquals (rack.preferredHeight(), 6 * RackView::rowHeight);

            int asked = 0;
            rack.onAddChannel = [&asked] { ++asked; };

            for (auto* child : rack.getChildren())
                if (auto* button = dynamic_cast<juce::TextButton*> (child))
                    button->onClick();

            expectEquals (asked, 1);

            for (int i = 0; i < 11; ++i)
                channels.add();

            rack.rebuild();
            rack.setSize (662, rack.preferredHeight());
            expectEquals (rack.preferredHeight(), 17 * RackView::rowHeight);

            rack.paintAt (rack.cellBounds (15, 15).getCentre(), false);
            expect (engine.getStep (0, channels[15].slot, 15));

            channels.remove (0);
            rack.rebuild();
            rack.paintAt (rack.cellBounds (14, 0).getCentre(), false);
            expect (engine.getStep (0, channels[14].slot, 0));
        }

        beginTest ("removing the selected channel keeps the selection on a real one");
        {
            Engine engine;
            ChannelList channels (engine);
            RackView rack (engine, channels);
            rack.setSize (912, rack.preferredHeight());
            rack.select (4);
            channels.remove (4);
            rack.rebuild();
            expectEquals (rack.selectedChannel(), 3);
        }

        beginTest ("removing a channel above the selected one keeps the same channel selected");
        {
            Engine engine;
            ChannelList channels (engine);
            RackView rack (engine, channels);
            rack.select (3);                                     // 808
            channels.remove (0);
            rack.rebuild();
            expectEquals (channels[rack.selectedChannel()].name, juce::String ("808"));

            channels.add();                                      // takes the free first slot
            rack.rebuild();
            expectEquals (channels[rack.selectedChannel()].name, juce::String ("808"));
        }

        beginTest ("the mouse wheel over a volume knob is left for scrolling");
        {
            Engine engine;
            ChannelList channels (engine);
            RackView rack (engine, channels);
            int knobs = 0;

            for (auto* child : rack.getChildren())
                if (auto* knob = dynamic_cast<juce::Slider*> (child))
                {
                    ++knobs;
                    expect (! knob->isScrollWheelEnabled());
                }

            expectEquals (knobs, 5);
        }

        beginTest ("putting or removing a step is announced, so the piano roll can follow");
        {
            Engine engine;
            ChannelList channels (engine);
            RackView rack (engine, channels);
            rack.setSize (912, rack.preferredHeight());
            int edits = 0;
            rack.onEdit = [&edits] { ++edits; };

            rack.paintAt (rack.cellBounds (0, 0).getCentre(), false);
            rack.paintAt (rack.cellBounds (0, 0).getCentre(), false);    // already there
            rack.paintAt (rack.cellBounds (0, 0).getCentre(), true);
            expectEquals (edits, 2);
        }

        beginTest ("a sound dropped on the add row asks for a new channel");
        {
            Engine engine;
            ChannelList channels (engine);
            RackView rack (engine, channels);
            rack.setSize (912, rack.preferredHeight());
            int target = -1;
            rack.onFileDropped = [&target] (int index, const juce::File&) { target = index; };

            const auto path = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("x.wav").getFullPathName();
            rack.itemDropped ({ path, nullptr, { 100, 5 * RackView::rowHeight + 8 } });
            expectEquals (target, 5);
        }

        beginTest ("a cell with a pitched note or a roll looks different from a plain step");
        {
            Engine engine;
            ChannelList channels (engine);
            RackView rack (engine, channels);
            rack.setSize (912, rack.preferredHeight());
            engine.setStep (0, 0, 0, true);
            engine.setNote (0, 0, 1, 7, {});
            engine.setNote (0, 0, 2, 0, { 1, NoteType::roll3 });

            const auto picture = rack.createComponentSnapshot (rack.getLocalBounds(), true, 1.0f);
            const auto look = [&] (int step)
            {
                const auto cell = rack.cellBounds (0, step);
                return picture.getClippedImage (cell.reduced (2));
            };
            const auto differ = [] (const juce::Image& a, const juce::Image& b)
            {
                for (int y = 0; y < a.getHeight(); ++y)
                    for (int x = 0; x < a.getWidth(); ++x)
                        if (a.getPixelAt (x, y) != b.getPixelAt (x, y))
                            return true;

                return false;
            };

            expect (differ (look (0), look (1)));
            expect (differ (look (0), look (2)));
        }
    }
};

static RackChannelTests rackChannelTests;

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
