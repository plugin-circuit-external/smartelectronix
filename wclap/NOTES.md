# The Smartelectronix plugins

WCLAP ports of the 11 plugins in [smartelectronix](https://github.com/bdejong/smartelectronix), Bram de Jong's JUCE versions of his
plugins from the early 2000s (GPL-3.0). They are not official builds. The base is the repository's rolling release `latest`.

Build: `scripts/build-port.sh ../smartelectronix smexoscope` in `circuit-forge`, and the other names in `CMakeLists.txt` alike. Each
plugin is a bundle of its own. `CMakeLists.txt` reads the lists of sources and pictures from the original's. No submodules are needed.

## The editors

The originals' own. Bouncy, Crazy Ivan and One Ping Only have JUCE's generic editor in the original, here they have `circuit-forge`'s own
(`docs/page.md` there): the same parameters, with a live view of the sound. Liberation Sans replaces the system's font, a wider one doesn't
fit into MadShifta's faders. What the editors need beside parameters is in `frames.h`: the wave of Smexoscope,
the note that MadShifta plays, and the curve that is drawn in Cyanide2. Smexoscope starts with its dark skin, a page can't ask for the
system's; a double click beside the controls changes it, as in the original.

The factory programs of Cyanide2 (16) and SupaPhaser (64) are in the menu above the editor and in the parameter Program, as in JUCE's
VST3 version.

## What was changed

- `createEditor()` returns nothing in `module.wasm` (`SMARTELECTRONIX_HEADLESS`).
- A guard before and after each plugin: samples that aren't finite numbers become 0, the others stay below ±100 (+40 dBFS). It
  resets the plugin when its output isn't finite.
- A reset by the host does something: the originals have none, and delays, filters and held notes of before went on. Afterwards each
  plugin sounds like a new one with the same settings. Only Cyanide2's filters stay at their settings, a new one glides there.
- A state with a value that isn't a number is refused. It silenced most of the plugins until they were started again. Cyanide2 crashed
  with a damaged one: the length of its text and the points of its curve are checked now.
- SupaTrigga: a rising tempo while playing put the position behind the end of the measure, which could crash. So could a measure
  without a length.
- One Ping Only: pings below about 4 Hz got louder without end at 88.2 kHz and above.
- One Ping Only: a ping whose Dur went to 0 while it sounded rang for good. It ends there now.
- SupaPhaser, MadShifta: start anew instead of staying silent when they reach infinity. SupaPhaser got there with Min Env above Max Env
  and an input above 0 dB.
- MadShifta: a stop or "all notes off" ends the notes. Before, the pitch stayed and the Tune fader did nothing any more.
- Bouncy: above 52 kHz it got memory while playing, and lost what was in the delay.
- H2O: calculated its table of 4000 values twice for each block, now only after a change.
- Bitmurderer: one include moved from `PluginEditor.h` to `PluginEditor.cpp`, as in the other plugins.

Beside these cases the sound is the same as the original's, bit for bit, in 616 native renders.

## What doesn't work, as in the original

- Crazy Ivan is silent until something is turned up, or Randomise is used.
- One Ping Only starts with other random pings each time, also their default values. With Feedback at 100% nothing ever decays.
- MadShifta's delay times are those of 44.1 kHz, at higher rates they are shorter.
- SupaTrigga takes the beats of a bar as quarters: in 6/8 it is out of step after a start within a bar.
- SupaTrigga doesn't draw a new pattern in each bar: at many tempos rounding ends the bar too early, and the pattern stays.
- Bouncy's random amplitudes aren't in its state.
- SupaPhaser and One Ping Only can get very loud at extreme settings, there is no limiter.
