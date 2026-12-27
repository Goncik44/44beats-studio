#pragma once
#include <juce_core/juce_core.h>
#include <map>
#include <set>
#include <vector>
#include "SoundLibrary.h"

struct BrowserRow
{
    bool isFolder = false;
    bool open = false;          // folders only
    int depth = 0;
    int file = -1;              // index into files(), -1 for folders
    juce::String text;
    juce::String path;          // folder rows: their folder; file rows: where the file is
    juce::File root;            // top rows: the scanned folder
};

/** What the browser list shows: a tree of folders, or a flat list while searching
    or looking at favourites. Favourites and added folders are kept in a small file. */
class BrowserModel
{
public:
    explicit BrowserModel (juce::File settingsFile);

    void setFiles (std::vector<SoundFile> newFiles)      { setIndex (indexSounds (std::move (newFiles))); }
    void setIndex (SoundIndex newIndex);                 // already sorted, cheap
    void setSearch (const juce::String& text);
    void setFavouritesOnly (bool only);
    bool isFavouritesOnly() const                        { return favouritesOnly; }
    void toggleFolder (const juce::String& path);

    const std::vector<BrowserRow>& rows() const          { return visible; }
    const std::vector<SoundFile>& files() const          { return index.sounds; }

    void toggleFavourite (const juce::File&);
    bool isFavourite (const juce::File&) const;

    const juce::Array<juce::File>& extraFolders() const  { return folders; }
    void addFolder (const juce::File&);
    void removeFolder (const juce::File&);

private:
    void addRows (const SoundFolder&, const juce::String& path, int depth);
    bool matches (const SoundFile&) const;
    void load();
    void save() const;
    void rebuild();

    const juce::File settings;
    SoundIndex index;
    std::vector<BrowserRow> visible;
    std::set<juce::String> openFolders, favourites;
    juce::Array<juce::File> folders;
    juce::StringArray words;
    bool favouritesOnly = false;
};
