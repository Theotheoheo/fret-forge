# Fretforge — an original polyphonic guitar-to-synth plugin

Play any guitar (normal pickup) and it is tracked note-by-note, then re-synthesised. Written from scratch.

## Get the Mac installer (pick ONE)
**A. On your own Mac (≈10 min the first time)**
1. `xcode-select --install` and `brew install cmake` (once)
2. In Terminal: `cd` into this folder and run `./build_mac.sh`
3. Double-click the `Fretforge-macOS.pkg` it creates (right-click > Open the first time; it is not notarised).

**B. No tooling on your Mac — let GitHub build it**
1. Create a free GitHub repo and push this folder to it (the workflow is in `.github/workflows/`).
2. Actions tab > "Build macOS installer" > Run workflow. ~10 min later download `Fretforge-macOS-pkg` from the run's Artifacts.

The .pkg installs `Fretforge.component` (AU) and `Fretforge.vst3`, universal (Apple Silicon + Intel), macOS 11+.

## Using it in Ableton Live
1. Install, then Live > Settings > Plug-Ins: turn on Use Audio Units and/or VST3, click *Rescan*.
2. Make an **audio track**, input = your interface/guitar channel, Monitor = *In*.
3. Drop *Fretforge* on it (Plug-ins browser > Fretforge). Set *Dry Guitar* to 0 for pure synth.
4. Tip: keep your interface buffer at 128–256 samples. Turn the guitar's volume up — the tracker likes a bright, clear signal.
Note: Live does not route MIDI out of audio-effect plug-ins to other tracks, so the **MIDI/MPE out** switch is mainly useful
in the Standalone app or other hosts (Reaper, Bitwig, Logic, etc.). In Live use Fretforge's own synth.
If macOS says the plug-in is damaged/blocked: `sudo xattr -dr com.apple.quarantine /Library/Audio/Plug-Ins/Components/Fretforge.component /Library/Audio/Plug-Ins/VST3/Fretforge.vst3`

## Source layout
- `Source/Tracker.h` polyphonic tracker (FFT → peaks → harmonic salience → multi-f0 → note tracks)
- `Source/Synth.h` per-string voices, sub, harmony, filter, glide, snap-to-key
- `Source/PluginProcessor.*` JUCE plugin, parameters, MIDI/MPE out
- `Source/PluginEditor.*` custom interface (live per-voice note display + knobs)
- `test/` engine tests: `g++ -O2 -std=c++17 test/test_tracker.cpp -o tt && ./tt` (also `test_synth.cpp`)

## Honest status / limitations
- Verified: tracker + synth on synthetic plucked strings (pitch ±5 cents, chords/octaves, snap, sub, harmony); processor and editor compile against JUCE 8.0.6 headers.
- **Not yet done:** a full macOS build, loading in Ableton, seeing the UI rendered, and testing with a real guitar. Expect to tune thresholds.
- Latency ≈ 25–45 ms to note onset. Chords with shared partials may miss a note. Unsigned/un-notarised installer.
