# Decyzje i odłożone drobiazgi

## Etap 1

- Pre-flight T2/T3 (Clock, Hit): Engine consumes advance(numSamples, Hit*, maxHits); signatures match - ok. Engine::setBpm comes from the window thread while Clock lives on the audio thread - Ruling: Engine stores bpm in std::atomic and applies it to Clock inside process() - no locks in the audio callback - cost if wrong: tempo change is one block late.
- Ruling: project moved from Documents to Desktop/44beats-studio - user asked for a Desktop folder mid-task - cost if wrong: folder has to be moved back
- Task 1: Ruling: added test.sh (build + run tests) and /utf-8 - task-done needs one test command; Polish strings need UTF-8 - cost if wrong: none
- Task 3: Ruling: added src/Text.h for UTF-8 Polish strings; Engine keeps the sample as loaded and resamples again on device change - cost if wrong: none
- Task 4: Ruling: file chooser opens in Documents/claude music master/drumkits when it exists - the user's packs are there - cost if wrong: one extra click elsewhere.
- Task 4: Ruling: Play with no sample shows a hint instead of running silently - a beginner would think it is broken - cost if wrong: none.
- Task 4: Ruling: samples load on the window thread in stage 1 (max 30 s) - background loading comes with the browser in stage 3 - cost if wrong: short freeze on a slow disk.
- Final: Ruling: a FLAC damaged only partway still loads with a silent end - JUCE's reader reports no error and silent tails are normal in real samples - cost if wrong: one cut-off sound, noticed by ear.
- Final: Ruling: the reviewer's finding 5 (10 min, 150% scaling, unplugging on real hardware) goes to the user as a checklist - the app must not be opened on their screen - cost if wrong: a dropout or scaling fault found late.
- Final: Ruling: loading on the window thread stays until stage 3 - loads took 0-2 ms - cost if wrong: short freeze on a slow disk.
- Final: Ruling: a change of the Windows default device while the current one works is not followed - the sound keeps playing where it was - cost if wrong: user restarts the app after switching.
- Final: Ruling: tempo/sample/folder not remembered between runs - saving is stage 5 - cost if wrong: two clicks per start.
- Final: Ruling: no audio device screen, no drag and drop, no installer yet - later stages or out of scope - cost if wrong: added later.
- Final: Ruling: visual match to the mock-up not reviewed - the reviewer had no mock-up; I compared the colours only - cost if wrong: look adjusted in stage 2.
- Final: minor (deferred): holding Space toggles Play/Stop repeatedly
- Final: minor (deferred): tempo cannot be typed, only dragged
- Final: minor (deferred): a busy device is reported as "not found", and is retried only when the device list changes
- Final: minor (deferred): some variable-bitrate MP3 files report a wrong length
- Final: minor (deferred): no low-pass before downsampling (96 kHz files can alias)
- Final: minor (deferred): overlapping hits can clip until there is a mixer/limiter (stage 6)
- Final: minor (deferred): test.sh does not configure a fresh clone
