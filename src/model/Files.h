#pragma once
#include <juce_core/juce_core.h>

/** A typed name with this ending added when it has none. The dialog only asked about the name
    as typed, so a file already called like the result is never the one written. */
inline juce::File withEnding (const juce::File& file, const juce::String& extension)
{
    if (file.hasFileExtension (extension))
        return file;

    const auto added = file.getSiblingFile (file.getFileName() + "." + extension);   // not put in place of "v.2"
    return added.exists() ? added.getNonexistentSibling() : added;
}
