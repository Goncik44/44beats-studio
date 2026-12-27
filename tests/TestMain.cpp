#include <juce_core/juce_core.h>
#include <iostream>

struct ConsoleRunner : juce::UnitTestRunner
{
    void logMessage (const juce::String& message) override { std::cout << message << std::endl; }
};

int main()
{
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
