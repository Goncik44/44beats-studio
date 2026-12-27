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
};

/** What the browser list shows: a tree of folders, or a flat list while searching
    or looking at favourites. Favourites and added folders are kept in a small file. */
class BrowserModel
{
public:
    explicit BrowserModel (juce::File settingsFile);

    void setFiles (std::vector<SoundFile> newFiles);
    void setSearch (const juce::String& text);
    void setFavouritesOnly (bool only);
    bool isFavouritesOnly() const                        { return favouritesOnly; }
    void toggleFolder (const juce::String& path);

    const std::vector<BrowserRow>& rows() const          { return visible; }
    const std::vector<SoundFile>& files() const          { return sounds; }

    void toggleFavourite (const juce::File&);
    bool isFavourite (const juce::File&) const;

    const juce::Array<juce::File>& extraFolders() const  { return folders; }
    void addFolder (const juce::File&);
    void removeFolder (const juce::File&);

private:
    struct NaturalOrder
    {
        bool operator() (const juce::String& a, const juce::String& b) const   { return a.compareNatural (b) < 0; }
    };

    struct Folder
    {
        std::map<juce::String, Folder, NaturalOrder> folders;
        std::vector<int> files;
    };

    void addRows (const Folder&, const juce::String& path, int depth);
    bool matches (const SoundFile&) const;
    void load();
    void save() const;
    void rebuild();

    const juce::File settings;
    std::vector<SoundFile> sounds;                       // sorted by folder, then name
    Folder tree;
    std::vector<BrowserRow> visible;
    std::set<juce::String> openFolders, favourites;
    juce::Array<juce::File> folders;
    juce::StringArray words;
    bool favouritesOnly = false;
};
