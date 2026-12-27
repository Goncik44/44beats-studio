#include "SoundLibrary.h"
#include "FoldCase.h"
#include <algorithm>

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

            found.push_back ({ file, folder, name, foldCase (folder + "/" + name), root });
        }
    }

    if (shouldStop())
        return {};

    return found;
}

SoundIndex indexSounds (std::vector<SoundFile> sounds)
{
    SoundIndex index;
    index.sounds = std::move (sounds);

    std::sort (index.sounds.begin(), index.sounds.end(), [] (const SoundFile& a, const SoundFile& b)
    {
        const int byFolder = a.folder.compareNatural (b.folder);
        return byFolder != 0 ? byFolder < 0 : a.name.compareNatural (b.name) < 0;
    });

    for (int i = 0; i < (int) index.sounds.size(); ++i)
    {
        const auto& sound = index.sounds[(size_t) i];
        const auto parts = juce::StringArray::fromTokens (sound.folder, "/", {});
        auto* folder = &index.tree;

        for (const auto& part : parts)
            folder = &folder->folders[part];

        folder->files.push_back (i);
        index.roots[parts[0]] = sound.root;
    }

    return index;
}
