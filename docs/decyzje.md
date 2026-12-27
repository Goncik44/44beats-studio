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

## Etap 2

- Task 2: complete (./test.sh: 286 passed). Ruling: added drag() and onSilentChannel to RackView - fast drags and empty channels were in Review Focus - cost if wrong: none.
- Task 3: complete (./test.sh: 300 passed; window pictures at 1280 and 960 checked). Ruling: added RackView::syncControls, a drawn knob and tests/Snapshot.cpp (pictures without opening a window) - the user forbade windows during testing - cost if wrong: none.
- Task 3: Ruling: the position display shows "step / 16", not the mock-up's bar : step - there are no bars until the playlist (stage 5) - cost if wrong: one label.
- Final: Ruling: previews start before the block's hits, so a preview no longer swallows an 808 hit - came free with the preview fix - cost if wrong: none.
- Final: Ruling: placing a step while stopped plays the sound - as in the mock-up - cost if wrong: one line to remove.
- Final: Ruling: clicking a lit step with the left button keeps it (right removes) - the mock-up and the spec say so - cost if wrong: small change.
- Final: Ruling: pattern changes take effect at once, not at the end of the bar - the plan asks for changes during playback - cost if wrong: add a queued switch.
- Final: Ruling: the 600 px minimum window height at 200% on 1080p stays, the window starts maximised there - cost if wrong: slightly cut bottom on one setup.
- Final: Ruling: visual match to the mock-up was not reviewed by the agent; I compared the pictures myself - cost if wrong: look adjusted later.
- Final: minor (deferred): the knob does not show the volume number
- Final: minor (deferred): old messages stay on screen until the next load
- Final: minor (deferred): a failed default sound at startup is not reported if a later one loads
- Final: minor (deferred): the playing-step highlight freezes if the sound card disappears
- Final: minor (deferred): clicks made with no sound card all play when it returns
- Final: minor (deferred): the mouse button mapping, mute light and knob have no tests
- Final: minor (deferred): demo beat code for pictures ships inside the app
- 808 ucina poprzednią nutę (jak "cut itself" w FL), pozostałe kanały nakładają się.
- Wyjście ma stały zapas −6 dB do czasu miksera (etap 6).
- 5 stałych kanałów; dodawanie kanałów nie weszło do etapu 3 (nie było go w planie), przeniesione do etapu 4.
- Klik w nazwę kanału wybiera go i odtwarza; "Wczytaj dźwięk" wczytuje do wybranego (piano roll to etap 4).
- Przy starcie kick, clap, hi-hat i 808 ładują się z paczki `01-hard-trap`, jeśli jest na dysku.

## Etap 3

- Klik = odsłuch; dwuklik, Enter albo przeciągnięcie = na kanał. Szukanie i ulubione pokazują płaską listę.
- Ulubione i dodane foldery są w `%APPDATA%/44beats studio/browser.txt`.
- Ruling: background scan lives in src/browser/LibraryScan, and the packs folder starts open - without it the packs hide behind one extra click - cost if wrong: one click.
- Ruling: browser column 228 px (mock-up 200) - sixteen steps and the search box both fit at 960 - cost if wrong: a few pixels.
- Final: fixed (RED→GREEN, suite 409/409): "Cisza"/Esc did not stop a sound tried on a channel; Space could type into the search box after clicking elsewhere; the selection was lost after opening a folder or clicking a star; a double click opened and closed a folder; some added folders could not be removed; a very large library froze the window while sorting.
- Final: Ruling: more than 5 channels moves to stage 4 - not in this stage's spec row or plan - cost if wrong: user waits one stage for a sixth channel.
- Final: Ruling: no drag from Windows Explorer, no folder watching (new files show after restart), open folders not remembered, a folder added inside another shows its sounds twice, favourites of a removed folder stay in the file but hidden - the plan asks for none of these - cost if wrong: small later additions.
- Final: Ruling: files over 30 s are not previewed - the plan asks for a message - cost if wrong: long loops cannot be heard in the browser.
- Final: minor (deferred): search does not ignore case for Polish letters (ł, ś, ć)
- Final: minor (deferred): Esc or Play during a slow load does not cancel that preview
- Final: minor (deferred): a failed preview keeps its message and leaves the previous preview playing
- Final: minor (deferred): an empty search or favourites list does not say "nothing found"
- Final: minor (deferred): long names are cut off and there are no tooltips
- Final: minor (deferred): the scan follows folder links and shows Recycle Bin files when a whole drive is added
- Final: minor (deferred): an offline network folder in the list can stall the window while its row is checked
- Final: minor (deferred): at exit a thread stuck on a slow drive is killed after 4 s
- Final: minor (deferred): resampling a long sample runs on the window thread (about 20 ms)
- Final: minor (deferred): a failed save of favourites is not reported
- Final: minor (deferred): the window wiring in MainView has no tests
- Na etap 5 (zapis projektu): kanał musi pamiętać pełną ścieżkę dźwięku, nie tylko nazwę.

## Etap 4

- Pattern ma 1 takt (16 kroków); wysokości -12..+12 półtonów wokół oryginału ("C5"); do 16 kanałów.
- Nuta bez długości gra cały dźwięk (krok w racku i zwykły klik); z długością kończy się tam, gdzie nuta.
- Slide jak w FL: przesuwa grający dźwięk, bez nowego uderzenia. Rolki: 2, 3 lub 4 uderzenia na krok.
- Ruling: the five starting channels moved from Channels.h into src/model/ChannelList - saving the project (stage 5) needs them outside the window - cost if wrong: none.
- Ruling: the roll keeps at least 240 px, so in the smallest window the rack shows five rows and scrolls to "+ Dodaj kanał" - cost if wrong: one scroll at 960x600 only.
- Final: fixed (RED→GREEN, suite 574/574): a slide starting where a note ends hit again instead of sliding; removing a channel moved the selection to another one; a slide could not be added on a long note's own row; a shaky click cut a note short; the mouse wheel over a knob changed the volume instead of scrolling; the open piano roll did not follow the selection.
- Final: Ruling: a slide bends every ringing voice of its channel, so a chord becomes one pitch - 808s are single notes - cost if wrong: melody chords cannot use slide.
- Final: Ruling: no velocity, copy/paste, multi-select, undo, or longer patterns - not in the plan - cost if wrong: more clicking; undo is the one a beginner will miss first.
- Final: Ruling: pitched-up sounds are not filtered against aliasing and dense rolls can clip - the mixer and limiter come in stage 6 - cost if wrong: slight harshness at high pitches.
- Final: minor (deferred): the piano roll does not say when its channel has no sound
- Final: minor (deferred): removing a channel deletes its notes without asking (the menu says so)
- Final: minor (deferred): nothing shows notes above or below the visible rows, and dragging does not scroll
- Final: minor (deferred): a note given a length cannot be set back to "whole sound" except by erasing and clicking again
- Final: minor (deferred): the window wiring for adding, removing and late loads has no tests
- Na etap 5: `ChannelList` musi umieć odtworzyć zapisaną listę kanałów; `playTick` ma dostawać numer patternu jako parametr (playlista gra kilka naraz); piano roll ma pamiętać pattern od naciśnięcia myszy.

## Etap 5

- 8 patternów; prawy klik w przycisk patternu kopiuje do niego wybrany pattern.
- Playlista: 5 ścieżek, 128 taktów. Utwór kończy się na ostatnim klocku i gra od początku. Ten sam pattern dwa razy w takcie gra raz.
- PAT/SONG (klawisz L) zatrzymuje granie. Klik w numer taktu ustawia, skąd rusza Play.
- Na dole okna jest playlista albo piano roll, gdy jest otwarty (F5 / F7).
- Projekt to plik `.44beats` (JSON), domyślnie w `Dokumenty\44beats studio`. Dźwięki są zapisane jako ścieżki, nie są kopiowane do projektu.
- Nowy, Otwórz i zamknięcie programu pytają o niezapisane zmiany; samo przełączenie patternu lub PAT/SONG nie jest zmianą.
- Ruling: the save questions live in src/model/ProjectActions with injected dialogs - their order is tested without any window - cost if wrong: one extra small class.
- Ruling: playlist rows stretch with the panel (32..56 px) - a fixed height left half the panel empty - cost if wrong: none.
- Final: fixed (RED→GREEN, suite 751/751): a save that was cut short (full disk) replaced the last good file and said it had saved; while a song played the playlist jumped back to the playing bar, so a drag could paint or erase many bars.
- Final: Ruling: closing in the milliseconds before a just-chosen sound has loaded asks nothing - the project does not hold that sound yet - cost if wrong: one sound to choose again.
- Final: Ruling: the song loops to bar 1, not to the chosen start bar - as FL plays the whole song - cost if wrong: replaying one part means choosing the start again.
- Final: Ruling: the start bar is not saved with the project - it is where you listen from, not part of the song - cost if wrong: one click after opening.
- Final: Ruling: two patterns hitting one channel together are louder, and pitched rolls can clip - the mixer and limiter come in stage 6 - cost if wrong: distortion on busy bars.
- Final: Ruling: copying a pattern replaces the target without a second question (the menu says so), missing sounds are reported in the status line only, pressing N in the save question means "Nie zapisuj" (usual dialog shortcut) - cost if wrong: there is no undo for a copy or a discard.
- Final: minor (deferred): erasing the song's last bar while it plays jumps to bar 1 in mid-bar
- Final: minor (deferred): a typed name with another ending gets `.44beats` added, and a file of that longer name would be replaced without asking
- Final: minor (deferred): the window wiring for New/Open (stopping loads of the old project) has no automated test
- Na etap 6: eksport do WAV ma grać piosenkę raz do końca (dziś silnik zapętla); mikser musi trafić do pliku projektu i do `writeProject`, inaczej jego zmiany nie będą liczone jako niezapisane.

## Etap 6

- Mikser (F9 albo przycisk „Mikser”): na każdym kanale suwak głośności, gałka Filtr (w lewo = przytłumiony), Przester, Pogłos, Echo i Sidechain; na Masterze suwak i Limiter (domyślnie włączony).
- Echo powtarza co 3 kroki w tempie. Sidechain ścisza kanał przy każdej nucie górnego kanału w racku (zwykle Kick).
- Eksport WAV (Ctrl+E): w trybie SONG cały utwór raz, w PAT wybrany pattern 4 razy, potem wybrzmienie; 44,1 kHz, 24 bity, stereo.
- Projekty zapisują się w wersji 2; starsze otwierają się z wyłączonymi efektami. Program sprzed etapu 6 nie otworzy nowych projektów.
- Ruling: effects are on/off with settings chosen by us, only filter and faders are continuous - a beginner has less to get wrong - cost if wrong: add knobs later.
- Ruling: export runs on the window thread - cost if wrong: the window freezes briefly during export.
- Ruling: with the mixer open the panel takes 300 px, so at 960x600 the rack shows three rows and scrolls - faders need room - cost if wrong: more scrolling in the smallest window.
- Final: fixed (RED→GREEN, suite 898/898): export cut off a sound that was still playing (a pause inside it, or longer than 20 s); switching the limiter on a loud beat made a jump.
- Final: Ruling: the sidechain source changes when the top channel is removed - the rule is "the top channel" - cost if wrong: move nothing, but the pumping follows another sound.
- Final: Ruling: browser previews skip the master fader but pass the limiter; a mono output plays the left side only; the file ends with about a second of silence - cost if wrong: none worth a change now.
- Final: minor (deferred): a fully muted beat (or master at 0) exports as a silent file and reports success
- Final: minor (deferred): a typed export name with another ending gets `.wav` added, and a file of that longer name would be replaced without asking
- Final: minor (deferred): no tests for a tempo change while the echo rings, or for sample rates other than 44,1 and 48 kHz
- Na etap 7: wtyczka to instrument na kanale - jej wyjście ma iść przez `Channel::bus` (efekty, fader, sidechain); eksport kopiuje projekt do drugiego silnika, więc musi też kopiować stan wtyczek.

## Etap 7

- Wtyczki: przycisk „Wtyczka...” nad rackiem. Wtyczka trafia na zaznaczony kanał, gdy jest pusty, inaczej na nowy. „Okno wtyczki” otwiera jej okno. Kanał ma dźwięk albo wtyczkę.
- Szukane foldery: systemowe foldery VST3, `Documents\claude music master\surge` (tam jest przenośny Surge XT) i dodane przez użytkownika (`%APPDATA%\44beats studio\plugin-folders.txt`).
- Projekty zapisują się w wersji 3 (opis i ustawienia wtyczki); starsze otwierają się bez zmian. Program sprzed etapu 7 nie otworzy nowych projektów.
- Ruling: plugins are listed by file name and loaded only when picked - a broken plugin cannot stop the start - cost if wrong: an effect is offered and refused only when picked.
- Ruling: MIDI note 60 + pitch; a rack step is one step long; slide notes play as ordinary notes; rolls retrigger - as FL does with VST plugins - cost if wrong: no glide on plugin channels.
- Ruling: a double click in the browser does not replace a plugin, dragging a sound onto its channel does - cost if wrong: one more step to replace.
- Ruling: a loaded plugin processes one silent block with the project tempo - Surge keeps the tempo in its settings and the project looked changed right after Open - cost if wrong: none seen.
- Ruling: the plugin window is owned by the program window, so it stays above it - cost if wrong: odd window stacking; not tried on screen.
- Ruling: with plugins the unsaved-changes star is checked every 2 s - reading Surge settings takes 3 ms - cost if wrong: the star is late.
- Final: fixed (RED→GREEN, suite 1035/1035; with window checks and Surge XT 1070/1070): a double click or "Wczytaj dźwięk" could erase a missing plugin's settings; a moved plugin was never found again; the export could cut a plugin's echo at a pause over 1 s (now waits 5 s, keeps 1 s).
- Final: Ruling: a crashing plugin takes the program down (plugins run inside it) - cost if wrong: unsaved work lost.
- Final: Ruling: plugin delay is not compensated; only the first instrument of a file is offered; "cut itself" does nothing on plugins; Space does not play while a plugin window has the keyboard; plugins hear the song position from Play, not from the start bar - cost if wrong: none worth a change now.
- Final: Ruling: a removed plugin stays in memory until its slot is used again - it keeps destruction off the audio thread - cost if wrong: memory.
- Final: minor (deferred): a note held while the sound card changes gets no note-off
- Final: minor (deferred): a tried-out note can cut a sequenced note of the same pitch short (same block only)
- Final: minor (deferred): when picking a plugin fails, the selected channel's plugin window still opens
- Final: minor (deferred): an added plugin folder cannot be removed in the program; the folders are searched on every click of "Wtyczka..."
- Final: minor (deferred): dragging in the mixer or playlist reads every plugin's settings on each change (stutter with many plugins)
- Final: minor (deferred): save does not check the 200 MB limit that open has
- Final: minor (deferred): export reports success without saying that a missing plugin's channel is not in the file
- Final: minor (deferred): no wait cursor while a project with plugins opens
- Na etap 8: instalator musi brać tylko program (nie testową wtyczkę); otwieranie projektu dwuklikiem może użyć `MainView::openProject`; folder `claude music master` to ustawienie z tego komputera.


## MCP (sterowanie przez Claude)

- Plik → „Sterowanie przez Claude (MCP)”. Wyłączone, dopóki użytkownik go nie włączy; wybór zapamiętany (`%APPDATA%\44beats studio\mcp-on.txt`).
- Adres: `http://127.0.0.1:47844/mcp`, tylko ten komputer. Żądania ze stron WWW (nagłówek Origin, obcy Host) są odrzucane. Każdy program na tym komputerze może się połączyć, gdy sterowanie jest włączone.
- Narzędzia: get_project, set_transport, set_notes, set_playlist, set_mixer, find_sounds, load_sound, export_wav. Dźwięki tylko z przeglądarki, eksport zawsze do nowego pliku w `Muzyka\44beats studio`.
- Ruling: no tool removes channels, loads plugins, or opens/saves/starts projects - nothing of the user's can be lost but notes, mixer and playlist of the open project - cost if wrong: the user does those by hand.
- Ruling: set_notes and set_playlist replace (there is no undo in the program yet) - cost if wrong: a pattern the user made by hand is overwritten when asked for a new one.

## Szlif (2026-12-27)

- Cofnij / przywróć (Ctrl+Z, Ctrl+Y, menu Plik): nuty, playlista, kanały z dźwiękami i wtyczkami, mikser, tempo; 100 kroków. Zapamiętywane po puszczeniu myszy. Ruling: settings inside a plugin window are not undone, and the shown pattern is not switched - cost if wrong: a plugin knob is turned back by hand.
- Pomoc (F1 albo „?”), podpowiedzi po najechaniu (wcześniej w ogóle się nie pokazywały), wpisywanie tempa, „Wyczyść nuty” pod prawym przyciskiem na patternie, usuwanie dodanych folderów z wtyczkami.
- Naprawione: przytrzymana Spacja przełączała Play w kółko; komunikaty zostawały na zawsze (teraz 15 s); szukanie nie znało wielkich polskich liter; puste wyniki bez słowa; eksport wyciszonego bitu udawał sukces; eksport milczał o brakującej wtyczce; dopisana końcówka mogła nadpisać inny plik; po nieudanym wyborze wtyczki otwierało się cudze okno; czytanie ustawień wtyczek przy każdym ruchu w mikserze; brak kursora czekania przy otwieraniu projektu z wtyczkami.
- Nadal odłożone: nuta bez końca po zmianie karty dźwiękowej, próbka nuty skracająca tę samą z sekwencji, limit 200 MB przy zapisie, nuty poza widokiem piano rolla, powrót długości nuty do „cały dźwięk” (można cofnąć Ctrl+Z), ASIO, instalator (etap 8).

