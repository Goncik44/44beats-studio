#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "Theme.h"
#include "Text.h"

/** How to make a first beat, and the keys. Lies over the window; a click puts it away. */
class HelpView : public juce::Component
{
public:
    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colours::black.withAlpha (0.7f));
        auto panel = getLocalBounds().withSizeKeepingCentre (juce::jmin (860, getWidth() - 40),
                                                             juce::jmin (440, getHeight() - 40));
        g.setColour (colours::panel);
        g.fillRoundedRectangle (panel.toFloat(), 10.0f);

        panel.reduce (28, 20);
        auto foot = panel.removeFromBottom (24);
        auto left = panel.removeFromLeft (panel.getWidth() * 3 / 5);
        panel.removeFromLeft (20);

        column (g, left, "Pierwszy bit",
                { "1. Kliknij kratki w wierszu Kick: lewy wstawia, prawy usuwa.",
                  "2. Dodaj Clap na 5. i 13. kratce, a Hi-hat co drugą.",
                  "3. Naciśnij Spację: gra w kółko. Zmieniaj kratki w trakcie.",
                  "4. Kliknij nazwę 808 i ułóż nuty basu w piano rollu.",
                  "5. Inne dźwięki: z lewej kliknij (odsłuch), dwuklik (na kanał).",
                  "6. Utwór: ułóż patterny P1-P8 w playliście i włącz SONG.",
                  "7. Gotowe? Ctrl+E zapisuje plik WAV." });
        column (g, panel, "Skróty",
                { "Spacja: Play / Stop", "Ctrl+Z: cofnij", "Ctrl+Y: przywróć", "Ctrl+S: zapisz", "Ctrl+O: otwórz",
                  "Ctrl+N: nowy projekt", "Ctrl+E: eksport WAV", "L: PAT / SONG", "F5: playlista",
                  "F7: piano roll", "F9: mikser", "Esc: cisza" });

        g.setColour (colours::muted);
        g.setFont (juce::FontOptions (13.0f));
        g.drawText (utf8 ("Kliknij gdziekolwiek albo naciśnij Esc, żeby zamknąć."), foot, juce::Justification::centred);
    }

    void mouseUp (const juce::MouseEvent&) override     { setVisible (false); }

private:
    static void column (juce::Graphics& g, juce::Rectangle<int> area, const char* title,
                        std::initializer_list<const char*> lines)
    {
        g.setColour (colours::accent);
        g.setFont (juce::FontOptions (18.0f, juce::Font::bold));
        g.drawText (utf8 (title), area.removeFromTop (34), juce::Justification::centredLeft);

        g.setColour (colours::text);
        g.setFont (juce::FontOptions (14.0f));
        const int height = juce::jmin (28, area.getHeight() / (int) lines.size());

        for (const auto* line : lines)
            g.drawFittedText (utf8 (line), area.removeFromTop (height), juce::Justification::centredLeft, 1);
    }
};
