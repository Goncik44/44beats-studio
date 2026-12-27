#include "SampleLoader.h"
#include "Text.h"

juce::Result loadSample (const juce::File& file, std::shared_ptr<const Sample>& out)
{
    if (! file.existsAsFile())
        return juce::Result::fail (utf8 ("Nie ma takiego pliku: ") + file.getFileName());

    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    const std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));

    const auto unreadable = utf8 ("To nie jest plik dźwiękowy albo jest uszkodzony: ") + file.getFileName();

    if (reader == nullptr || reader->lengthInSamples <= 0 || reader->sampleRate <= 0.0 || reader->numChannels == 0)
        return juce::Result::fail (unreadable);

    if ((double) reader->lengthInSamples > reader->sampleRate * 30.0)
        return juce::Result::fail (utf8 ("Plik jest dłuższy niż 30 sekund: ") + file.getFileName());

    auto sample = std::make_shared<Sample>();
    sample->sampleRate = reader->sampleRate;
    sample->audio.setSize (juce::jmin (2, (int) reader->numChannels), (int) reader->lengthInSamples);

    // A decoder can give up and still report success, leaving only zeros (seen with cut-off FLAC).
    if (! reader->read (&sample->audio, 0, sample->audio.getNumSamples(), 0, true, true)
        || juce::exactlyEqual (sample->audio.getMagnitude (0, sample->audio.getNumSamples()), 0.0f))
        return juce::Result::fail (unreadable);

    out = std::move (sample);
    return juce::Result::ok();
}
