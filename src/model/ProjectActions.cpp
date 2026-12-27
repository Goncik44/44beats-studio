#include "ProjectActions.h"

namespace
{
    constexpr const char* extension = "44beats";
}

ProjectActions::ProjectActions (ProjectSession& s, Dialogs d) : session (s), dialogs (std::move (d)) {}

void ProjectActions::startNew()
{
    ifSafeToDiscard ([this]
    {
        session.startNew();

        if (onReplaced != nullptr)
            onReplaced();
    });
}

void ProjectActions::open()
{
    ifSafeToDiscard ([this]
    {
        busy = true;
        dialogs.chooseToOpen ([this] (juce::File file)
        {
            busy = false;

            if (file == juce::File())
                return;

            if (const auto result = session.open (file); result.failed())
            {
                if (onProblem != nullptr)
                    onProblem (result.getErrorMessage());
            }
            else if (onReplaced != nullptr)
            {
                onReplaced();
            }
        });
    });
}

void ProjectActions::close (std::function<void()> quit)
{
    ifSafeToDiscard (std::move (quit));
}

void ProjectActions::ifSafeToDiscard (std::function<void()> then)
{
    if (busy)
        return;

    if (! session.isDirty())
    {
        then();
        return;
    }

    busy = true;
    dialogs.askAboutChanges ([this, then] (Answer answer)
    {
        busy = false;

        if (answer == Answer::discard)
            then();
        else if (answer == Answer::save)
            save ([then] (bool written)
            {
                if (written)
                    then();
            });
    });
}

void ProjectActions::save (std::function<void (bool)> done)
{
    if (busy)
        return;

    if (session.file() == juce::File())
    {
        saveAs (std::move (done));
        return;
    }

    const bool written = write (session.file());

    if (done != nullptr)
        done (written);
}

void ProjectActions::saveAs (std::function<void (bool)> done)
{
    if (busy)
        return;

    busy = true;
    dialogs.chooseToSave ([this, done] (juce::File file)
    {
        busy = false;
        bool written = false;

        if (file != juce::File())
        {
            if (! file.hasFileExtension (extension))       // added, not put in place of "v.2"
                file = file.getSiblingFile (file.getFileName() + "." + extension);

            written = write (file);
        }

        if (done != nullptr)
            done (written);
    });
}

bool ProjectActions::write (const juce::File& file)
{
    if (const auto result = session.save (file); result.failed())
    {
        if (onProblem != nullptr)
            onProblem (result.getErrorMessage());

        return false;
    }

    if (onSaved != nullptr)
        onSaved();

    return true;
}
