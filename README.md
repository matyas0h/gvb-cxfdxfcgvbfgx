# Pitchcraft – pitch-correction VST3 (original implementation)

Signal chain: YIN pitch detector -> key/scale/MIDI note quantiser -> retune-speed smoothing -> period-synchronous two-tap pitch shifter.

## Parameters
Key, Scale (Chromatic / Major / Minor / Harmonic Minor / Major & Minor Pentatonic / Custom), Retune Speed (0 ms = hard "T-Pain" snap),
Flex-Tune (cents of tolerance left untouched), Amount, Mix, Reference A (415-466 Hz), MIDI Target Mode, 12 Custom Note toggles.

## Build (Windows, for FL Studio)
1. Install Visual Studio 2022 (Desktop C++ workload) and CMake.
2. In this folder:
   cmake -B build -G "Visual Studio 17 2022"
   cmake --build build --config Release --target Pitchcraft_VST3
3. Copy build\Pitchcraft_artefacts\Release\VST3\Pitchcraft.vst3 to C:\Program Files\Common Files\VST3\
4. FL Studio: Options > Manage plugins > Find installed plugins (verify scan on). Add it on a mixer insert slot.

macOS/Linux: same CMake commands (use -DCMAKE_BUILD_TYPE=Release; on Linux install ALSA/X11/freetype dev packages; build with -j2 if RAM is tight).

## Tests
g++ -O2 -std=c++17 tests/test_core.cpp -o test_core && ./test_core   (15 checks, DSP core only)

## MIDI Target Mode
Held MIDI notes (pitch classes) become the allowed notes. In FL Studio, route a MIDI/piano-roll channel to the plugin's MIDI input
via the plugin wrapper's MIDI input port setting.

## Known limits
- Monophonic voice only (70-1000 Hz). No formant preservation yet (large shifts sound chipmunk/"manly").
- Generic parameter UI (no custom graphics / pitch meter).
- Latency is ~15 ms (reported to host).

## Easiest: get the .vst3 without installing anything
Push this folder to a GitHub repo -> Actions tab -> "Build Pitchcraft VST3" -> download artifact "Pitchcraft-VST3-Windows"
(unzip, copy Pitchcraft.vst3 to C:\Program Files\Common Files\VST3\, rescan in FL Studio).
