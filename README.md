# 44beats studio

Prosty program do robienia bitów na Windows 10/11 (64-bit), w duchu FL Studio: channel rack, piano roll ze slide i rolkami, playlista, mikser z efektami, eksport WAV, instrumenty VST3 i sterowanie przez Claude (MCP).

## Pobranie

W zakładce **Releases** pobierz plik `.zip`, rozpakuj i uruchom `44beats studio.exe`. Po starcie naciśnij **F1**.

- Program nie jest podpisany, więc Windows może ostrzec przy pierwszym uruchomieniu („Więcej informacji”, potem „Uruchom mimo to”).
- Dźwięki nie są dołączone. Dodaj własny folder przyciskiem **Dodaj folder** po lewej.

## Budowanie

Potrzebne: Visual Studio 2026 z C++ i CMake 3.22+. JUCE pobiera się sam.

```
cmake -S . -B build
cmake --build build --config Release --target Studio
```

Testy: `./test.sh` (Git Bash).

## Licencja JUCE

Program korzysta z [JUCE](https://juce.com), które ma własne warunki (licencja komercyjna albo AGPLv3).
