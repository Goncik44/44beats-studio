#pragma once
#include <juce_core/juce_core.h>
#include "Text.h"

/** What the message line shows: a lasting warning about the sound card plus the latest note. */
class StatusLine
{
public:
    void setDeviceMissing (bool isMissing)     { deviceMissing = isMissing; }
    void setNote (const juce::String& text)    { note = text; }

    bool hasNote() const                       { return note.isNotEmpty(); }

    juce::String text() const
    {
        if (! deviceMissing)
            return note;

        const auto warning = utf8 ("Nie znaleziono urządzenia audio");
        return note.isEmpty() ? warning : warning + ". " + note;
    }

private:
    juce::String note;
    bool deviceMissing = false;
};
