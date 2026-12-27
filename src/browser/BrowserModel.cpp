#include "BrowserModel.h"
#include "FoldCase.h"
#include <algorithm>

BrowserModel::BrowserModel (juce::File settingsFile) : settings (std::move (settingsFile))
{
    load();
    rebuild();
}

void BrowserModel::setIndex (SoundIndex newIndex)
{
    index = std::move (newIndex);
    rebuild();
}

void BrowserModel::setSearch (const juce::String& text)
{
    words = juce::StringArray::fromTokens (foldCase (text), " \t", {});
    words.removeEmptyStrings();
    rebuild();
}

void BrowserModel::setFavouritesOnly (bool only)
{
    favouritesOnly = only;
    rebuild();
}

void BrowserModel::toggleFolder (const juce::String& path)
{
    if (openFolders.erase (path) == 0)
        openFolders.insert (path);

    rebuild();
}

bool BrowserModel::matches (const SoundFile& sound) const
{
    if (favouritesOnly && ! isFavourite (sound.file))
        return false;

    for (const auto& word : words)
        if (! sound.key.contains (word))
            return false;

    return true;
}

void BrowserModel::addRows (const SoundFolder& folder, const juce::String& path, int depth)
{
    for (const auto& [name, child] : folder.folders)
    {
        const auto childPath = path.isEmpty() ? name : path + "/" + name;
        const bool open = openFolders.count (childPath) > 0;

        visible.push_back ({ true, open, depth, -1, name, childPath });

        if (depth == 0)
            visible.back().root = index.roots[name];

        if (open)
            addRows (child, childPath, depth + 1);
    }

    for (const int i : folder.files)
    {
        const auto& sound = index.sounds[(size_t) i];
        visible.push_back ({ false, false, depth, i, sound.name, sound.file.getFullPathName() });
    }
}

void BrowserModel::rebuild()
{
    visible.clear();

    if (words.isEmpty() && ! favouritesOnly)
    {
        addRows (index.tree, {}, 0);

        // An added folder with no sounds (yet) still needs a row, so it can be removed.
        for (const auto& folder : folders)
        {
            const bool shown = std::any_of (index.roots.begin(), index.roots.end(),
                                            [&folder] (const auto& root) { return root.second == folder; });

            if (shown)
                continue;

            const auto note = ! folder.isDirectory() ? " (brak folderu)"
                              : index.sounds.empty() ? "" : " (pusty)";
            const auto name = folder.getFileName().isNotEmpty() ? folder.getFileName() : folder.getFullPathName();

            visible.push_back ({ true, false, 0, -1, name + note, {}, folder });
        }

        return;
    }

    for (int i = 0; i < (int) index.sounds.size(); ++i)
    {
        const auto& sound = index.sounds[(size_t) i];

        if (matches (sound))
            visible.push_back ({ false, false, 0, i, sound.name, sound.file.getFullPathName() });
    }
}

bool BrowserModel::isFavourite (const juce::File& file) const
{
    return favourites.count (file.getFullPathName()) > 0;
}

void BrowserModel::toggleFavourite (const juce::File& file)
{
    if (favourites.erase (file.getFullPathName()) == 0)
        favourites.insert (file.getFullPathName());

    save();

    if (favouritesOnly)
        rebuild();
}

void BrowserModel::addFolder (const juce::File& folder)
{
    if (folders.addIfNotAlreadyThere (folder))
    {
        save();
        rebuild();
    }
}

void BrowserModel::removeFolder (const juce::File& folder)
{
    folders.removeAllInstancesOf (folder);
    save();
    rebuild();
}

void BrowserModel::load()
{
    // One entry per line: "fav<tab>path" or "dir<tab>path". Anything else is ignored.
    for (const auto& line : juce::StringArray::fromLines (settings.loadFileAsString()))
    {
        const auto kind = line.upToFirstOccurrenceOf ("\t", false, false);
        const auto path = line.fromFirstOccurrenceOf ("\t", false, false);

        if (! juce::File::isAbsolutePath (path))
            continue;

        if (kind == "fav")
            favourites.insert (path);
        else if (kind == "dir")
            folders.addIfNotAlreadyThere (juce::File (path));
    }
}

void BrowserModel::save() const
{
    juce::StringArray lines;

    for (const auto& path : favourites)
        lines.add ("fav\t" + path);

    for (const auto& folder : folders)
        lines.add ("dir\t" + folder.getFullPathName());

    settings.getParentDirectory().createDirectory();
    settings.replaceWithText (lines.joinIntoString ("\n"), false, false, "\n");
}
