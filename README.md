# ParticleBox by Cold Rock Software

Model **CR-810**.

![ParticleBox](docs/ParticleBox.png)

Polyphonic granular sample-cloud synthesizer. AU + VST3 + CLAP, macOS Universal (Apple Silicon + Intel), version 1.0.0.
Made for percussive droplet keys, deep sub-layered granular basses, glassy crystalline plucks, shimmering evolving pads, frozen drones, reverse stutters and glitches, warm woody mallets, vocal and flute clouds, bell chimes and ambient washes.

## Sources
- **12 built-in sources**, synthesised at start-up (no sample files, deterministic): GLASS HARP, BOWED WIRE, FELT PIANO, WOOD MARIMBA, BRASS BELL, BREATH FLUTE, RAIN & STATIC, PLUCKED NYLON, CHOIR VOWEL, METALLIC SCRAPE, WARM ORGAN, PERCUSSIVE CLICK.
- **User files**: drop a WAV, AIFF or FLAC file on the waveform display, or use the LOAD key. Files are converted to stereo if mono, DC-cleaned and peak-normalised, and swapped in without locking the audio thread. CLEAR removes the file. The file path is stored in the session; if the file is missing when the session reopens, the previously selected built-in source plays instead and the path is kept.

## Grain engine
Up to 10 polyphonic voices with clean voice stealing (oldest released voice first). Each voice spawns windowed grains:
- POSITION: where in the source a note starts; SPRAY: random scatter of grain starts.
- SIZE: 8 ms to 400 ms; DENSITY: grains started per second per voice (levels are normalised for the overlap).
- SCAN: drift speed through the source, -2x to +2x, 0 = FREEZE.
- WINDOW: smooth Hann (0%) to sharp trapezoid (100%); REVERSE: probability that a grain plays backwards.

## Tone and output
ROOT sets the key that plays the source at its original pitch, DETUNE fine-tunes in cents, JITTER adds a random pitch offset per grain, SUB adds a clean sine one octave below the played note. A multimode filter (LOW PASS, BAND PASS, HIGH PASS) with CUTOFF, RESO and FILTER ENV (the amplitude envelope moves the cutoff, bipolar), plus VELOCITY sensitivity. ADSR amplitude envelope, STEREO SPREAD (random pan per grain), a built-in stereo SPACE (0% is fully dry) with SPACE SIZE, and the OUTPUT fader. Pitch bend (+-2 st) and sustain pedal are supported.

Part of the Cold Rock Software family: graphite faceplate, amber LED knobs, walnut cheeks, POWER key (host bypass), preset menu with user presets, ABOUT screen with a link to [coldrocksoftware.com](https://coldrocksoftware.com), click-to-type value labels, MIDI learn, undo / redo, A/B, window SIZE and SOFT CLIP. The top display shows the active source waveform with live glowing grain playheads and the scan position.

| Plugin | Code | Manufacturer | AU type | Bundle id | Version |
|--------|------|--------------|---------|-----------|---------|
| ParticleBox | Crpb | Crau | aumu | com.coldrockaudio.particlebox | 1.0.0 |

The manufacturer code `Crau` and the `com.coldrockaudio.*` bundle id are shared by every Cold Rock plugin.
The version is set only in `CMakeLists.txt` (`PARTICLEBOX_VERSION`) and appears only on the ABOUT screen.

## Parameters
| Section | Parameters (id) |
|---------|-----------------|
| GRAIN | Source (source), Position (position), Spray (spray), Size (size), Density (density), Scan (scan), Window (window), Reverse (reverse) |
| TONE | Root (root), Detune (detune), Jitter (jitter), Sub (sub), Filter (filter), Cutoff (cutoff), Reso (resonance), Filter Env (filterEnv) |
| AMP & SPACE | Attack (attack), Decay (decay), Sustain (sustain), Release (release), Velocity (velocity), Spread (spread), Space (space), Space Size (spaceSize), Output (dB), Bypass (POWER) |

## Presets (18)
Init (default), Bell Chimes, Breath Flute Cloud, Crystal Pluck, Deep Granular Bass, Droplet Keys, Dusty Organ, Felt Piano Dust,
Frozen Drone, Glitch Hopper, Haunted Choir Cloud, Rain Wash, Reverse Stutter, Rubber Pluck Bass, Scraped Metal, Shimmer Pad,
Twinkle Particles, Warm Wood Mallets.

## Safety
No allocation or locks on the audio thread, smoothed parameters, denormals flushed, DC blocker, soft ceiling plus the shared safety limiter, non-finite values caught.

## Layout
- `ParticleBox/`: processor (parameters, presets, MIDI, user-file loading and state), `SampleBank.h` (built-in sources), `GrainEngine.h` (voices and grains), `SpaceDSP.h` (space), editor and `ParticleStage` (waveform display, drag-and-drop, LOAD / CLEAR)
- `Shared/`: the Cold Rock UI / editor / processor / features / MIDI learn / DSP helpers (identical in every plugin repo)
- `Test/Main.cpp`: offline tests, renders and UI snapshots (CrsTest, not shipped)
- `.github/workflows/`: Windows and Linux CI builds (manual only)

## CLAP
A CLAP build (id `com.coldrockaudio.particlebox`) comes from
[free-audio/clap-juce-extensions](https://github.com/free-audio/clap-juce-extensions), because JUCE 9.0.6 has no native CLAP.
Like JUCE it is not committed: clone it next to `CMakeLists.txt` at the commit pinned in `Shared/ColdRockBuild.cmake`, then build the `ParticleBox_CLAP` target.

## Requirements
macOS 12+, Xcode command line tools, CMake 3.22+, Ninja, git.

## Build (JUCE is cloned for the build and deleted afterwards)
```
git clone https://github.com/juce-framework/JUCE.git && git -C JUCE checkout 654bdbc
git clone https://github.com/free-audio/clap-juce-extensions.git
git -C clap-juce-extensions checkout 1a1f724153f7fe9960804b045d8d708f3eb29ac3
git -C clap-juce-extensions submodule update --init --recursive
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

## Test
```
build/CrsTest_artefacts/Release/CrsTest <outDir>        # preset, diversity, source, user-file, state, automation and stress checks + UI snapshots
build/CrsTest_artefacts/Release/CrsTest <outDir> wav    # a WAV of every preset
```
