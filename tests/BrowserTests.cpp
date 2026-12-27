#include <juce_core/juce_core.h>
#include "browser/BrowserModel.h"
#include "browser/SoundLibrary.h"

namespace
{
    // A small pack on disk: two folders, one nested, plus files that must be skipped.
    struct Pack
    {
        Pack()
        {
            root = juce::File::createTempFile ("packs").getChildFile ("Trap");

            for (const auto* path : { "Kicks/Kick 2.wav", "Kicks/Kick 10.wav", "Kicks/._Kick 2.wav",
                                      "808/Long/Deep 808.flac", "808/notes.txt", "__MACOSX/Kick.wav",
                                      ".git/hidden.wav", "top.mp3" })
                made = root.getChildFile (path).create().wasOk() && made;
        }

        ~Pack() { root.getParentDirectory().deleteRecursively(); }

        std::vector<SoundFile> scan() const { return scanSounds ({ root }, [] { return false; }); }

        juce::File root;
        bool made = true;
    };

    juce::String describe (const BrowserModel& model)
    {
        juce::StringArray lines;

        for (const auto& row : model.rows())
            lines.add (juce::String::repeatedString (" ", row.depth) + (row.isFolder ? (row.open ? "- " : "+ ") : "")
                       + row.text);

        return lines.joinIntoString ("|");
    }
}

struct BrowserTests : juce::UnitTest
{
    BrowserTests() : juce::UnitTest ("Browser") {}

    void runTest() override
    {
        const Pack pack;
        const auto settings = juce::File::createTempFile ("txt");

        beginTest ("the scan keeps sound files and skips the rest");
        {
            expect (pack.made);
            juce::StringArray found;

            for (const auto& sound : pack.scan())
                found.add (sound.folder + "/" + sound.name);

            found.sort (false);
            expectEquals (found.joinIntoString ("|"),
                          juce::String ("Trap/808/Long/Deep 808|Trap/Kicks/Kick 10|Trap/Kicks/Kick 2|Trap/top"));
        }

        beginTest ("a scan can be interrupted, and a folder that is gone is fine");
        {
            expect (scanSounds ({ pack.root }, [] { return true; }).empty());
            expect (scanSounds ({ pack.root.getChildFile ("nothing") }, [] { return false; }).empty());
        }

        beginTest ("folders start closed and open on request, numbers in order");
        {
            BrowserModel model (settings);
            model.setFiles (pack.scan());
            expectEquals (describe (model), juce::String ("+ Trap"));

            model.toggleFolder ("Trap");
            expectEquals (describe (model), juce::String ("- Trap| + 808| + Kicks| top"));

            model.toggleFolder ("Trap/Kicks");
            expectEquals (describe (model), juce::String ("- Trap| + 808| - Kicks|  Kick 2|  Kick 10| top"));

            model.toggleFolder ("Trap");
            expectEquals (describe (model), juce::String ("+ Trap"));
        }

        beginTest ("search finds every word anywhere in the path, as a flat list");
        {
            BrowserModel model (settings);
            model.setFiles (pack.scan());
            model.setSearch ("  808 LONG ");
            expectEquals (describe (model), juce::String ("Deep 808"));
            model.setSearch ("kick 10");
            expectEquals (describe (model), juce::String ("Kick 10"));
            model.setSearch ("zzz");
            expectEquals (describe (model), juce::String());
            model.setSearch ({});
            expectEquals (describe (model), juce::String ("+ Trap"));
        }

        beginTest ("search ignores the case of Polish letters too");
        {
            const auto polish = juce::File::createTempFile ("polish");
            expect (polish.getChildFile (juce::String::fromUTF8 ("\xc5\x81\xc3\xb3""d\xc5\xba.wav")).create().wasOk());
            BrowserModel model (settings);
            model.setFiles (scanSounds ({ polish }, [] { return false; }));
            model.setSearch (juce::String::fromUTF8 ("\xc5\x82\xc3\xb3""d\xc5\xba"));
            expectEquals ((int) model.rows().size(), 1);
            model.setSearch (juce::String::fromUTF8 ("\xc5\x81\xc3\x93""D\xc5\xb9"));
            expectEquals ((int) model.rows().size(), 1);
            polish.deleteRecursively();
        }

        beginTest ("favourites and added folders are remembered");
        {
            const auto kick = pack.root.getChildFile ("Kicks/Kick 2.wav");
            const auto extra = pack.root.getChildFile ("808");

            {
                BrowserModel model (settings);
                model.toggleFavourite (kick);
                model.addFolder (extra);
                model.addFolder (extra);
            }

            BrowserModel again (settings);
            again.setFiles (pack.scan());
            expect (again.isFavourite (kick));
            expectEquals (again.extraFolders().size(), 1);
            expect (again.extraFolders()[0] == extra);

            again.setFavouritesOnly (true);
            expectEquals (describe (again), juce::String ("Kick 2"));
            again.toggleFavourite (kick);
            expectEquals (describe (again), juce::String());

            again.removeFolder (extra);
            expectEquals (BrowserModel (settings).extraFolders().size(), 0);
        }

        beginTest ("every added folder has its own row to remove it by, also when empty or gone");
        {
            settings.deleteFile();
            const auto first = pack.root.getChildFile ("808/Long"), second = pack.root.getChildFile ("other/Long"),
                       gone = pack.root.getChildFile ("gone"), empty = pack.root.getChildFile ("empty");
            expect (second.getChildFile ("x.wav").create().wasOk() && empty.createDirectory().wasOk());

            BrowserModel model (settings);

            for (const auto& folder : { first, second, gone, empty })
                model.addFolder (folder);

            // before the first scan has finished
            expectEquals ((int) model.rows().size(), 4);

            model.setFiles (scanSounds ({ first, second, gone, empty }, [] { return false; }));
            expectEquals (describe (model), juce::String ("+ Long|+ Long (2)|+ gone (brak folderu)|+ empty (pusty)"));
            expect (model.rows()[0].root == first && model.rows()[1].root == second);
            expect (model.rows()[2].root == gone && model.rows()[3].root == empty);

            model.removeFolder (second);
            model.removeFolder (gone);
            expect (describe (model).contains ("Long") && ! describe (model).contains ("gone"));
        }

        settings.deleteFile();

        beginTest ("a damaged settings file is ignored");
        {
            settings.replaceWithText ("rubbish\nfav\t\ndir\tnot a path\n\x01\x02");
            const BrowserModel model (settings);
            expectEquals (model.extraFolders().size(), 0);
        }

        beginTest ("five thousand files are filtered quickly");
        {
            std::vector<SoundFile> many;

            for (int i = 0; i < 5000; ++i)
            {
                const auto folder = "Pack " + juce::String (i % 20) + "/Kicks";
                const auto title = "Kick " + juce::String (i);
                many.push_back ({ pack.root.getChildFile (title + ".wav"), folder, title, (folder + "/" + title).toLowerCase() });
            }

            BrowserModel model (settings);
            const auto started = juce::Time::getMillisecondCounter();
            model.setFiles (std::move (many));
            model.setSearch ("kick 49");
            expect (model.rows().size() > 100);
            model.setSearch ({});
            expectEquals ((int) model.rows().size(), 20);
            expectLessThan ((int) (juce::Time::getMillisecondCounter() - started), 200);
        }

        settings.deleteFile();
    }
};

static BrowserTests browserTests;
