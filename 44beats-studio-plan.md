# 44beats studio: plan

## Po co
Własny program do robienia bitów na Windows: działa jak FL Studio, ale jest prostszy. Cel to płynność, ładny i nienachalny wygląd oraz tysiące dźwięków.

## Decyzje
- C++ i JUCE 9, cały wygląd rysowany natywnie (bez WebView).
- Wtyczki VST3 (VST2 i wbudowane wtyczki FL nie zadziałają).
- Bez nagrywania z mikrofonu.
- Wzór wyglądu i działania: ostatnia makieta.

## Kompatybilność, szybkość, wygląd
| Wymaganie | Konkretnie |
|---|---|
| System | Windows 10 (1607 lub nowszy) i Windows 11, 64-bit |
| Karty dźwiękowe | WASAPI i DirectSound; ASIO do rozważenia po etapie 8 |
| Pliki dźwiękowe | WAV, AIFF, FLAC, MP3; różne częstotliwości próbkowania |
| Ekrany | ostry obraz przy skalowaniu Windows 100-200% |
| Szybkość | granie bez trzasków przy buforze 512; reakcja na klik od razu |
| Wygląd | ciemny, spokojny, kolory i układ z makiety |

## Rozważane podejścia
| Podejście | Za | Przeciw | Wynik |
|---|---|---|---|
| Okno webowe (Electron) | szybko o ładny wygląd | brak łatwej obsługi VST | odrzucone po wyborze VST |
| JUCE z wyglądem w WebView | można przenieść makietę | dwie technologie naraz | odrzucone przez Ciebie |
| Rust (np. egui i cpal) | płynny, mniej błędów pamięci, Rust już zainstalowany | brak dojrzałej gotowej obsługi wtyczek VST3 po stronie programu | dobry wybór bez VST |
| JUCE z wyglądem natywnym | jedna technologia, najlepsza płynność | wygląd dłużej się dopieszcza | **wybrane** |

## Etapy
Każdy kończy się programem, który można uruchomić i sprawdzić.

| Etap | Co powstaje | Gotowe, gdy |
|---|---|---|
| 1. Okno i dźwięk | pusty program, Play/Stop, tempo, jeden sampel | gra w rytmie bez trzasków przez 10 minut |
| 2. Channel rack | kroki (lewy wstawia, prawy usuwa), wyciszanie, głośność, patterny | bit z czterech kanałów gra i zmienia się w trakcie grania |
| 3. Przeglądarka | foldery z paczkami, wyszukiwarka, odsłuch, ulubione | 5000 plików przewija się i przeszukuje bez zacięć |
| 4. Piano roll | nuty o różnej długości, slide dla 808, rolki | 808 ślizga się słyszalnie między nutami |
| 5. Playlista | układanie patternów, tryb PAT/SONG, zapis i odczyt projektu | zapisany utwór po otwarciu brzmi tak samo |
| 6. Mikser i efekty | suwaki, przester, pogłos, echo, filtr, sidechain, limiter, eksport WAV | plik WAV brzmi jak w programie |
| 7. Wtyczki VST3 | wyszukanie wtyczek, ich okna, zapis ustawień w projekcie | Surge XT gra z piano rolla i pamięta brzmienie |
| 8. Szlif i instalator | wygląd, skróty klawiszowe, plik instalacyjny | instaluje się i uruchamia jak zwykły program |

## Jak pilnujemy płynności
- Dźwięk liczy osobny wątek, który nie czeka na okno ani na dysk.
- Sample wczytują się w tle.
- Po każdym etapie: granie bez trzasków, natychmiastowa reakcja na klik, płynne przewijanie.

## Co jest na komputerze
- Jest: Visual Studio Community 2026 z narzędziami C++.
- CMake z Visual Studio (4.3.1) wystarczy.
- Do zrobienia: pobrać JUCE 9.0.7; doinstalować Surge XT jako VST3 przed etapem 7.
- Licencja JUCE: darmowa (Starter) do 20 000 USD przychodu z programów zrobionych z JUCE w ciągu 12 miesięcy; powyżej trzeba płacić.

## Poza zakresem
Mikrofon, VST2, otwieranie projektów `.flp`, wersja na telefon i Maca.
