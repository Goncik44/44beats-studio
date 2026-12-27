#include "SoundLibrary.h"

namespace
{
    constexpr size_t mostFiles = 100000;    // a whole drive added by mistake stays usable

    bool isSkipped (const juce::String& relativePath)
    {
        // Hidden folders, macOS leftovers ("._name" files and __MACOSX).
        return relativePath.startsWithChar ('.') || relativePath.contains ("/.")
            || relativePath.startsWith ("__MACOSX/") || relativePath.contains ("/__MACOSX/");
    }
}

std::vector<SoundFile> scanSounds (const juce::Array<juce::File>& roots,
                                   const std::function<bool()>& shouldStop)
{
    std::vector<SoundFile> found;
    juce::StringArray labels;

    for (const auto& root : roots)
    {
        if (! root.isDirectory())
            continue;

        auto label = root.getFileName();

        for (int n = 2; labels.contains (label, true); ++n)
            label = root.getFileName() + " (" + juce::String (n) + ")";

        labels.add (label);

        for (const auto& entry : juce::RangedDirectoryIterator (root, true, "*", juce::File::findFiles))
        {
            if (shouldStop())
                return {};

            if (found.size() >= mostFiles)
                break;

            const auto file = entry.getFile();
            const auto relative = file.getRelativePathFrom (root).replaceCharacter ('\\', '/');

            if (isSkipped (relative) || ! file.hasFileExtension ("wav;aif;aiff;flac;mp3"))
                continue;

            const auto folder = relative.containsChar ('/') ? label + "/" + relative.upToLastOccurrenceOf ("/", false, false)
                                                            : label;
            const auto name = file.getFileNameWithoutExtension();

            found.push_back ({ file, folder, name, (folder + "/" + name).toLowerCase() });
        }
    }

    if (shouldStop())
        return {};

    return found;
}
