#include <juce_events/juce_events.h>
#include <iostream>

struct ConsoleRunner : juce::UnitTestRunner
{
    void logMessage (const juce::String& message) override { std::cout << message << std::endl; }
};

int main()
{
    const juce::ScopedJuceInitialiser_GUI juce;   // the device manager needs a message queue

    ConsoleRunner runner;
    runner.setAssertOnFailure (false);
    runner.runAllTests();

    int passes = 0, failures = 0;

    for (int i = 0; i < runner.getNumResults(); ++i)
    {
        passes   += runner.getResult (i)->passes;
        failures += runner.getResult (i)->failures;
    }

    std::cout << "RESULT: " << passes << " passed, " << failures << " failed" << std::endl;
    return failures == 0 ? 0 : 1;
}
