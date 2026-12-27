#pragma once
#include <functional>
#include "Project.h"

/** New, Open, Save and closing, with the questions between them.
    The window supplies the dialogs, so the order of things can be tested without any.
    Unsaved work is only thrown away when the answer says so, or after it was saved. */
class ProjectActions
{
public:
    enum class Answer { save, discard, cancel };

    struct Dialogs
    {
        std::function<void (std::function<void (Answer)>)> askAboutChanges;
        std::function<void (std::function<void (juce::File)>)> chooseToOpen;   // no file: cancelled
        std::function<void (std::function<void (juce::File)>)> chooseToSave;
    };

    ProjectActions (ProjectSession&, Dialogs);

    std::function<void()> onReplaced;                        // another project is in place now
    std::function<void()> onSaved;
    std::function<void (const juce::String&)> onProblem;      // something could not be done

    void startNew();
    void open();
    void save()                                              { save ({}); }
    void saveAs()                                            { saveAs ({}); }
    void close (std::function<void()> quit);
    bool isBusy() const                                      { return busy; }   // a question is open

private:
    void ifSafeToDiscard (std::function<void()> then);
    void save (std::function<void (bool)> done);
    void saveAs (std::function<void (bool)> done);
    bool write (const juce::File&);

    ProjectSession& session;
    Dialogs dialogs;
    bool busy = false;
};
