#include "BrowserModel.h"
#include <algorithm>

BrowserModel::BrowserModel (juce::File settingsFile) : settings (std::move (settingsFile))
{
    load();
}

void BrowserModel::setFiles (std::vector<SoundFile> newFiles)
{
    sounds = std::move (newFiles);

    std::sort (sounds.begin(), sounds.end(), [] (const SoundFile& a, const SoundFile& b)
    {
        const int byFolder = a.folder.compareNatural (b.folder);
        return byFolder != 0 ? byFolder < 0 : a.name.compareNatural (b.name) < 0;
    });

    tree = {};

    for (int i = 0; i < (int) sounds.size(); ++i)
    {
        auto* folder = &tree;

        for (const auto& part : juce::StringArray::fromTokens (sounds[(size_t) i].folder, "/", {}))
            folder = &folder->folders[part];

        folder->files.push_back (i);
    }

    rebuild();
}

void BrowserModel::setSearch (const juce::String& text)
{
    words = juce::StringArray::fromTokens (text.toLowerCase(), " \t", {});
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

void BrowserModel::addRows (const Folder& folder, const juce::String& path, int depth)
{
    for (const auto& [name, child] : folder.folders)
    {
        const auto childPath = path.isEmpty() ? name : path + "/" + name;
        const bool open = openFolders.count (childPath) > 0;

        visible.push_back ({ true, open, depth, -1, name, childPath });

        if (open)
            addRows (child, childPath, depth + 1);
    }

    for (const int i : folder.files)
        visible.push_back ({ false, false, depth, i, sounds[(size_t) i].name, sounds[(size_t) i].file.getFullPathName() });
}

void BrowserModel::rebuild()
{
    visible.clear();

    if (words.isEmpty() && ! favouritesOnly)
    {
        addRows (tree, {}, 0);
        return;
    }

    for (int i = 0; i < (int) sounds.size(); ++i)
        if (matches (sounds[(size_t) i]))
            visible.push_back ({ false, false, 0, i, sounds[(size_t) i].name, sounds[(size_t) i].file.getFullPathName() });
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
        save();
}

void BrowserModel::removeFolder (const juce::File& folder)
{
    folders.removeAllInstancesOf (folder);
    save();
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
