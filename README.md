# DrumForge

A one-plugin drum bus chain that listens to your kit and sets itself up.

## Get the plugin

### Option A: let GitHub build it (no compiler needed)
1. Create a new GitHub repository and upload the contents of this folder,
   including the hidden `.github` folder.
2. Open the Actions tab, pick "Build plugin", press "Run workflow" (it also runs on every push).
3. When it finishes, download the DrumForge-Windows or DrumForge-macOS artifact.

### Option B: build it yourself
Needs CMake 3.22+, Git, and Visual Studio 2022 or newer (Windows) or Xcode (macOS).

    cmake -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build --config Release

The result is in `build/DrumForge_artefacts/Release/`.

## Install
- Windows: copy `DrumForge.vst3` to `C:\Program Files\Common Files\VST3`
- macOS: copy it to `/Library/Audio/Plug-Ins/VST3` (AU goes in `.../Components`).
  The build is not notarised, so if your DAW refuses to load it run
  `sudo xattr -dr com.apple.quarantine /Library/Audio/Plug-Ins/VST3/DrumForge.vst3`

Then rescan plugins in your DAW.

## Use
1. Put DrumForge on the drum bus, first in the chain. Remove other bus processing.
2. Pick a style.
3. Loop the loudest section, press "Learn my drums", press play.
   It listens for 10 seconds (press again to stop early).
4. Tick "Compare with original" to check it is better and not just louder.

"Learn a reference": play a drums-only clip (a stem, playthrough or exposed drum
section) through the plugin, and its tonal balance replaces the style target.
Guitars in the clip will skew it. Do this on a spare pass, not during a bounce.

## Signal chain
auto gain, corrective and tone-match EQ, ring notch, cymbal de-harsh, transient
shaper, low band compressor, bus compressor, parallel smash, 4x saturation and
soft clip, width with mono lows, room, output. Peaks land around -5 dBFS.

## Limits
- The styles are hand-tuned interpretations, not measurements of those bands' records.
- It works on the stereo bus: no per-drum mixing and no sample replacement.

## Licence note
Built on JUCE 9, which is AGPLv3 or commercial. Check juce.com before distributing.

## Tests
    cmake -B build -DDRUMFORGE_TESTS=ON && cmake --build build --config Release
    ./build/DrumForgeTest_artefacts/Release/DrumForgeTest
