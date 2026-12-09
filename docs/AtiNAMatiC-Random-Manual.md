# AtiNAMatiC‑Random — User Manual

**Version 1.0.0 · ATIJ STUDIO · AtiNAMatiC Series**

One click, a whole new rig. AtiNAMatiC‑Random picks an amp capture, a cab, a coherent tone and a pedalboard of effects for you, from your own library or straight from TONE3000. It's built to get you playing fast, not to keep you turning knobs.

![AtiNAMatiC-Random](images/main.png)

---

## Contents

1. [Quick start](#1-quick-start)
2. [The window at a glance](#2-the-window-at-a-glance)
3. [Rig modes: AMP + CAB and FULL RIG](#3-rig-modes-amp--cab-and-full-rig)
4. [Your folders](#4-your-folders)
5. [Randomizing](#5-randomizing)
6. [Online Random (TONE3000)](#6-online-random-tone3000)
7. [Amp panel](#7-amp-panel)
8. [Model panel](#8-model-panel)
9. [FX pedals](#9-fx-pedals)
10. [Auto Level and loudness](#10-auto-level-and-loudness)
11. [Undo, Redo and Favourites](#11-undo-redo-and-favourites)
12. [Keyboard shortcuts and MIDI footswitch](#12-keyboard-shortcuts-and-midi-footswitch)
13. [Status bar](#13-status-bar)
14. [Signal chain](#14-signal-chain)
15. [Supported files](#15-supported-files)
16. [Installation and audio setup](#16-installation-and-audio-setup)
17. [What the app remembers, and where](#17-what-the-app-remembers-and-where)
18. [Troubleshooting](#18-troubleshooting)
19. [Tips](#19-tips)

---

## 1 Quick start

1. **Plug in.** In the standalone app, choose your audio interface once under **SETTINGS** (top right) (it's remembered). In a DAW, put the plugin on a DI guitar or bass track.
2. **Point it at your sounds.** Click **Amp Folder…** for amp‑only captures and **IR Folder…** for cab IRs. Optionally add a **Rig Folder…** (captures with the cab built in) and a **Space Folder…** (reverb IRs). Or skip all of this and use [Online Random](#6-online-random-tone3000).
3. **Pick a Genre**, leave **Chaos** around 35 %.
4. **Press RANDOMIZE** (or the space bar) until something grabs you.
5. **Like it? Save ★** (Ctrl+S). Like part of it? Tick a **Lock** and keep rolling.

That's it. Everything below is detail.

---

## 2 The window at a glance

![The main window with numbered call-outs](images/main-annotated.png)

| # | Control | What it's for |
|---|---|---|
| 1 | **AMP + CAB / FULL RIG** | Rig mode: amp captures through the IR loader, or captures with the cab already built in. See [section 3](#3-rig-modes-amp--cab-and-full-rig). |
| 2 | **Amp / Rig / IR / Space Folder…** | Your four libraries. See [section 4](#4-your-folders). |
| 3 | **Undo / Redo** | Step back and forth through rigs and tweaks (32 steps). |
| 4 | **Save ★ / Favs** | Save the current sound as a favourite, or recall one. |
| 5 | **Auto Level** | Keeps every new rig at the same volume. See [section 10](#10-auto-level-and-loudness). |
| 6 | **Chaos** | How far each roll strays from the genre's sweet spot. |
| 7 | **RANDOMIZE** | Rolls a new rig. Also: space bar, or any MIDI footswitch. |
| 8 | **ONLINE / Sign in** | Online Random from TONE3000, and your TONE3000 account. |
| 9 | **Genre / Dice** | What kind of sound to roll, and how adventurous. |
| 10 | **Lock** | Keep parts of the rig while everything else rolls. |
| 11 | **Amp panel** | Tone, gain, gate and blend knobs. See [section 7](#7-amp-panel). |
| 12 | **Model panel** | The loaded capture's format and its own knobs (if it has any). |
| 13 | **ALL FX** | Every pedal on or off at once. |
| 14 | **Pedal chips** | Drive, Mod, Delay, Reverb, EQ. Click to edit, click the LED to switch, double‑click to re‑roll. |
| 15 | **Status bar** | What's loaded, what's happening, and any error. |

Click the **AtiNAMatiC RANDOM** title for About and credits.

In the **standalone app** there's one more button in the header, **SETTINGS**, next to AMP + CAB. See [section 16](#16-installation-and-audio-setup).

---

## 3 Rig modes: AMP + CAB and FULL RIG

Captures come in two kinds, and the rig mode tells the app which one you're playing:

| | **AMP + CAB** | **FULL RIG** |
|---|---|---|
| Captures used | Amp only (no cab), from the **Amp Folder** | Amp *with* cab (and sometimes pedals) built in, from the **Rig Folder** |
| IR loader | **On**: Randomize also picks a cab IR | **Off**: the capture already has its cab |
| Online Random fetches | an amp capture **and** a cab IR | a full‑rig capture |
| Greyed out | Rig Folder | Amp Folder, IR Folder, Cab Bright, Cab lock |

![FULL RIG mode: the IR loader and its controls are greyed out](images/full-rig.png)

Switching modes crossfades the cab in or out, so there's no click. Switching doesn't load anything new by itself. Press **RANDOMIZE** to get a capture that matches the new mode.

The rig mode has **nothing to do with the FX**. Pedals are switched by **ALL FX** (see [section 9](#9-fx-pedals)), in either mode.

---

## 4 Your folders

| Button | Put in it | Used when |
|---|---|---|
| **Amp Folder…** | Amp‑only captures (no cab) | AMP + CAB |
| **Rig Folder…** | Full‑rig captures (cab built in) | FULL RIG |
| **IR Folder…** | Cab IRs | AMP + CAB |
| **Space Folder…** | Reverb / room / hall / plate IRs | Reverb set to **Space IR** |

- Click a folder button to **choose**, **rescan** or **clear** that folder. Sub‑folders are included.
- Every folder is **remembered**: in the standalone app, in every new plugin instance, and inside each DAW project.
- Folders the current mode doesn't use are greyed out, but still clickable.
- **Drag & drop** onto the window:
  - a **capture file** loads it as the amp right away;
  - an **IR file** loads it as the cab right away;
  - a **folder of captures** becomes the captures folder for the current mode (Amp or Rig);
  - a **folder of IRs** becomes the IR Folder.

- Folders are scanned in the background. The first time, each capture's real gain is also measured once (status bar: *measuring amp gain… N left*). Results are cached, so this happens only once per file.

See [Supported files](#15-supported-files) for every format.

---

## 5 Randomizing

**RANDOMIZE** builds a whole rig in one go: a capture (or two, blended), a cab IR, the amp‑panel tone, gate, the model's own knobs and, if **ALL FX** is on, the pedals. New rigs load in the background and swap in under a short fade, so playing never stops or clicks.

### Genre

Metal · Djent · Prog · Rock · Clean · Ambient · Experimental.

The genre decides how much gain the amp should have, the tone ranges and which pedals are likely. Amps are chosen by their **measured** gain, not by their file names, so *Metal* gets high‑gain captures and *Clean* gets clean ones even when the names say nothing. For conditioned captures with their own knob (a GuitarML capture with a gain knob, for example), knob 1 is dialled into the genre's range too. *Ambient* favours long delays and **Space IR** reverbs.

### Dice

- **Balanced** stays close to the genre.
- **Aggressive** runs hotter.
- **Experimental** widens everything.

### Chaos

Turn it up to stray further from the genre's sweet spot: wider tone ranges, rarer pedal types, more pedals on, and a chance of blending two amps (**A / B Mix**). At 0 % rolls stay tight and predictable. At 100 % anything goes.

### Locks

Ticked parts stay as they are while everything else rolls:

| Lock | Keeps |
|---|---|
| **Gain** | The capture(s), Gain, Tight and the model's knobs |
| **EQ** | Body, Mids, Presence |
| **Cab** | The cab IR and Cab Bright |
| **Gate** | The gate threshold |
| **FX** | Every pedal, exactly as it is |

### Re‑roll one pedal

**Double‑click a pedal chip** to re‑roll only that pedal, leaving the rest of the rig alone.

---

## 6 Online Random (TONE3000)

![Online Random switched on, before signing in](images/online.png)

With **ONLINE** on, every roll pulls its sounds straight from [TONE3000](https://www.tone3000.com). There's no searching and no browsing: it's totally random within your genre.

| Rig mode | Fetched from TONE3000 |
|---|---|
| AMP + CAB | a random **amp** capture and a random **cab** IR |
| FULL RIG | a random **full‑rig** capture |
| Reverb rolled as **Space IR** | also a random **Space** IR (rooms, halls, plates…) |

Your Genre, Dice, Chaos, tone, gate and FX settings work just as offline, and **Locks still apply** (with Gain locked, for example, only a new cab is fetched).

### Signing in (once)

1. Click **Sign in** (or switch ONLINE on). Your web browser opens TONE3000.
2. Log in with your free TONE3000 account and approve **AtiNAMatiC‑Random**.
3. The browser says *Signed in to TONE3000*. Close the tab. The button now shows your TONE3000 username.

You stay signed in across launches. Click your username to **sign out** or to **open the folder of downloaded captures**.

### How it picks

- The genre supplies the search words (for example amp names that suit it), with a random sort and page, so you hear a wide spread of the library.
- Each downloaded capture's gain is measured. If it doesn't fit the genre, up to three captures are tried and the best match is kept.
- While it fetches, the status bar shows *Fetching from TONE3000…* or *Downloading "…"*, and the indicator shows **◌ ONLINE**. When the new rig is in, the status bar names the capture and its creator.

### Downloaded captures

Every capture and IR you get is saved in the app's `TONE3000` folder (see [section 17](#17-what-the-app-remembers-and-where)), named after the tone, creator model and IDs. So **Undo, Redo and Favourites keep working offline**, and a capture you roll again isn't downloaded twice.

### When it can't reach TONE3000

If you're offline, signed out or TONE3000 reports a problem, **RANDOMIZE still works**: it rolls from your own folders and the status bar says why (for example *Online failed (no connection to TONE3000), rolled from your folders*).

---

## 7 Amp panel

| Knob | What it does | Range |
|---|---|---|
| **Tight** | Low cut before the amp, for a tighter low end | 60 – 220 Hz |
| **Body** | Low shelf after the amp | ±6 dB @ 120 Hz |
| **Mids** | Mid bell after the amp | ±6 dB @ 800 Hz |
| **Presence** | High shelf after the amp | ±6 dB @ 4 kHz |
| **Cab Bright** | High shelf after the cab: air, or less fizz (AMP + CAB only) | ±6 dB @ 3.5 kHz |
| **Gain** | Level into the amp | −6 … +18 dB |
| **Gate** | Noise gate on your guitar signal: **Off** at minimum, then a threshold from −100 to −40 dBFS. A 50 ms hold and 6 dB of hysteresis let notes ring out instead of chattering. | Off, −100 … −40 dBFS |
| **A / B Mix** | Blend toward a second amp, when a roll picks two (high Chaos) | A … B 100 % |
| **Mix** | Blend in your dry guitar signal, time‑aligned with the amp | 0 … 100 % |

The output level is handled by [Auto Level](#10-auto-level-and-loudness).

---

## 8 Model panel

Shows the loaded capture's format (NAM, GuitarML or AIDA‑X). *Conditioned* GuitarML and AIDA‑X captures (one capture covering a whole range of a knob, such as a gain or volume knob) show **up to four knobs** here, named *Knob 1*…*Knob 4* because the files don't name them, and Randomize rolls them as well. Plain captures (every `.nam`, for example) show no knobs.

---

## 9 FX pedals

![The FX strip with the Drive pedal selected](images/fx-drive.png)

**ALL FX: ON / OFF** switches every pedal at once. While it's off, Randomize leaves the pedals out completely. It works the same in both rig modes.

Each pedal chip shows its LED, name and current type:

- **Click the LED** to switch that pedal on or off.
- **Click the chip** to edit it. Its type and knobs appear below.
- **Double‑click the chip** to re‑roll just that pedal.

Pedals fade in and out over 15 ms, so switching never clicks.

| Pedal | Where | Types | Knobs |
|---|---|---|---|
| **Drive** | before the amp | Boost · Overdrive · Distortion · Fuzz | Drive, Tone, Level |
| **Mod** | after the amp | Chorus · Flanger · Phaser · Tremolo | Rate, Depth, Mix |
| **Delay** | after the amp | Digital · Tape · Ping‑Pong | Time (60 – 1200 ms), Feedback, Mix |
| **Reverb** | after the amp | **Classic** · **Space IR** | Size, Tone, Mix |
| **EQ** | after the amp | — | Low Cut (20 – 400 Hz), Mid Freq (250 Hz – 4 kHz), Mid Gain (±9 dB), High Cut (2 – 20 kHz) |

### Reverb: Classic and Space IR

![Reverb set to Space IR, playing a hall IR](images/fx-space-ir.png)

- **Classic** is the built‑in algorithmic reverb. **Size** goes from room to hall to huge.
- **Space IR** plays a real space: a room, hall, plate or ambience IR from your **Space Folder** (or from TONE3000 with Online Random). The chip shows the IR's name. In this mode:
  - **Size** sets the pre‑delay (0 – 80 ms);
  - **Tone** brightens or darkens the space (±6 dB);
  - **Mix** sets how much of it you hear.

Randomize picks Space IR more often for *Ambient*. Without a Space Folder (and with Online Random off) the reverb always rolls as Classic, so you never get a silent reverb.

![ALL FX off: the pedals are bypassed and dimmed](images/fx-all-off.png)

---

## 10 Auto Level and loudness

**Auto Level** (toolbar, on by default) makes every new rig play at about the same volume, so a clean Fender and a high‑gain Mesa don't jump out at different levels.

- It listens to the first quarter‑second you play on each new rig and sets the level, fading in over 30 ms on your first pick attack.
- After that it only makes slow, gentle trims (over about a second), for example as a long delay or reverb builds up. You'll never hear a sudden jump mid‑phrase.
- Hover over the button to see the current correction in dB.
- Switch it off to hear each capture's natural level.

On top of that, `.nam` captures are matched to the official NAM plugin's −18 dB reference using their loudness data, cab IRs are normalised, and a safety ceiling keeps the output below 0 dBFS.

---

## 11 Undo, Redo and Favourites

- **Undo / Redo** hold the last **32** rigs and tweaks. Knob moves are captured about 1.5 s after you stop turning.
- **Save ★** stores the current sound under a name. **Favs** lists them: click one to recall it, or delete it from the same menu. Favourites are shared by every instance of the plugin and the standalone app.
- Undo, Redo and Favourites recall the **sound** only: captures, IRs, knobs and pedals. They never change your Chaos, Genre, Dice, Locks, rig mode, ALL FX or ONLINE.

---

## 12 Keyboard shortcuts and MIDI footswitch

| Key | Action |
|---|---|
| **Space** | Randomize |
| **Ctrl+Z** | Undo |
| **Ctrl+Y** or **Ctrl+Shift+Z** | Redo |
| **Ctrl+S** | Save favourite |

**MIDI footswitch:** any MIDI **note**, **program change** or **CC press** (a value rising past 64) rolls a new rig, so you can keep both hands on the guitar. Holding a pedal down doesn't repeat. No setup is needed. In the standalone app, enable your MIDI device under **SETTINGS** (top right). In a DAW, route the MIDI track to the plugin.

The screen flashes on every roll, whether it came from the button, the space bar or a footswitch.

---

## 13 Status bar

**Left side:** how many captures and IRs are in the current mode's folders, gain measuring progress, the loaded amp(s) and cab. In Online mode it shows TONE3000 progress or the last online result. Load errors appear here in place of the normal text.

**Right side indicator:**

| Indicator | Meaning |
|---|---|
| **● AMP: ON** | A capture is loaded and playing |
| **○ AMP: OFF** | No capture loaded |
| **◌ LOADING** | A new rig is loading in the background (the old one keeps playing) |
| **◌ ONLINE** | Fetching from TONE3000 |
| **● LOAD FAIL** | The last file couldn't be loaded; the status bar says why |

---

## 14 Signal chain

```text
DI in → Gate → [Drive] → Tight → Gain → Amp A ⟷ Amp B
      → Body / Mids / Presence → Cab IR + Cab Bright → Dry/Wet Mix
      → [EQ → Mod → Delay → Reverb] → Auto Level → Output
```

`[ ]` = pedals, switched by **ALL FX**. The cab IR and Cab Bright are bypassed in **FULL RIG** mode.

The capture runs in mono, as in the official NAM plugin, at its own training sample rate. If your session runs at a different rate, audio is resampled around the capture and the small added latency is reported to your DAW, so everything stays in time. A mono input is spread to stereo, so the stereo delay and reverb work on a mono DI track.

---

## 15 Supported files

| Kind | Formats |
|---|---|
| Captures | NAM `.nam` (WaveNet, LSTM, ConvNet, A2 slimmable) · GuitarML `.json` (Proteus, NeuralPi…) · AIDA‑X `.json` and `.aidax` |
| Cab IRs | `.wav`, `.aif`, `.aiff`, `.flac`, trimmed to the first 200 ms and level‑normalised |
| Space IRs | `.wav`, `.aif`, `.aiff`, `.flac`, up to 8 s of tail kept |

- Mix every capture format in one folder. Unrelated `.json` files are ignored.
- File and folder names may contain any characters (accents, dashes, non‑Latin scripts).
- A damaged file is reported in the status bar and the previous rig keeps playing.

---

## 16 Installation and audio setup

### Installing

| | Windows 10/11 (64‑bit) | macOS 10.15+ (Apple Silicon + Intel) | Linux x86_64 |
|---|---|---|---|
| Download | `AtiNAMatiC-Random-<version>-Setup.exe` | `AtiNAMatiC-Random-<version>-macOS-Installer.pkg` | `AtiNAMatiC-Random-<version>-Linux-x86_64.tar.gz` |
| Install | Run it; tick the app, VST3 and/or CLAP | Open it; **Customize** to pick the app, VST3, AU and/or CLAP | Extract, then `./install.sh` (asks per format; `--all`, `--system`, `--uninstall`) |
| Standalone | `A-Random.exe` (Start menu, optional desktop icon) | `A-Random.app` in Applications | `atinamatic-random` (app menu) |
| VST3 | `C:\Program Files\Common Files\VST3\` | `/Library/Audio/Plug-Ins/VST3/` | `~/.vst3/` (or `/usr/local/lib/vst3/`) |
| CLAP | `C:\Program Files\Common Files\CLAP\` | `/Library/Audio/Plug-Ins/CLAP/` | `~/.clap/` (or `/usr/local/lib/clap/`) |
| AU | — | `/Library/Audio/Plug-Ins/Components/` | — |

- The installers aren't code‑signed. On Windows, if you see *Windows protected your PC*, click **More info**, then **Run anyway**. On macOS, if the installer can't be opened, go to **System Settings › Privacy & Security** and click **Open Anyway**.
- Windows builds need no Visual C++ Redistributable. On Linux, Online Random uses libcurl (already on almost every desktop; else `sudo apt install libcurl4`).
- The third‑party licences are installed with the app (Windows: Start menu › *Third-party notices*).
- Rescan plugins in your DAW after installing.

### SETTINGS (standalone app)

![The SETTINGS window](images/settings.png)

Click **SETTINGS** in the header:

- **NOW RUNNING** shows what's playing right now: driver, device, sample rate, buffer, round‑trip latency and channels.
- **Audio device type**: on Windows choose **ASIO** and your interface's driver for the lowest latency (also Windows Audio / WASAPI and DirectSound). With ASIO, set the buffer size in the driver's **Control Panel** if it isn't offered here.
- **Output / Input** and their **active channels**: enable the input your guitar is plugged into.
- **Sample rate** and **Audio buffer size**.
- **Active MIDI inputs**: tick your MIDI footswitch (see [section 12](#12-keyboard-shortcuts-and-midi-footswitch)).
- **Hear the guitar input**: on by default. Turn it off only if you play through another app at the same time.

Everything is saved the moment you change it and comes back next launch. The app also remembers where its window was.

---

## 17 What the app remembers, and where

Everything lives in one `AtiNAMatiC-Random` folder: on Windows `%APPDATA%\AtiNAMatiC-Random\`, on macOS `~/Library/AtiNAMatiC-Random/`, on Linux `~/.config/AtiNAMatiC-Random/`:

| File / folder | Holds |
|---|---|
| `AtiNAMatiC-Random.settings` | Standalone audio device, window position and last sound (macOS: in `~/Library/Application Support/`; Linux: `~/.config/AtiNAMatiC-Random.settings`) |
| `preferences.settings` | Your four library folders |
| `favorites.xml` | Your favourites |
| `amp-gain-cache.tsv` | Measured gain of each capture (safe to delete; it's rebuilt) |
| `tone3000.session` | Your TONE3000 sign‑in, protected (encrypted for your Windows account; readable only by you on macOS / Linux). Click *Sign out* or delete it to sign out |
| `TONE3000\` | Captures and IRs downloaded by Online Random |

In a DAW, each project also stores its own sound and folders.

---

## 18 Troubleshooting

| Problem | Fix |
|---|---|
| **No sound** | Check **● AMP: ON** in the corner. If it says AMP: OFF, choose an Amp Folder (or Rig Folder in FULL RIG mode) and press RANDOMIZE. In the standalone app, check **SETTINGS** (top right) and make sure the input channel your guitar is on is enabled and **Hear the guitar input** is ticked. |
| **Very quiet, or notes cut off** | Turn the **Gate** down (fully left is Off). |
| **FULL RIG plays nothing new** | FULL RIG uses the **Rig Folder**. Set one, or use Online Random. |
| **Thin, fizzy sound** | An amp‑only capture is playing without a cab. Use **AMP + CAB** with an IR Folder, or roll again. |
| **Reverb never rolls as Space IR** | Set a **Space Folder**, or turn on Online Random. |
| **"LOAD FAIL"** | The file is damaged or not a supported capture. The status bar names it. Randomize again; the previous rig keeps playing until a good one loads. |
| **Online: "sign‑in failed" / redirect error** | Sign in again from the **Sign in** button and finish in the same browser tab. |
| **Online: "port 53017 is busy"** | Another app (often another AtiNAMatiC app) is signing in at the same moment. Finish or close that, then try again. |
| **Online: "rate limit hit"** | TONE3000 limits how fast apps may ask. Wait a minute; your own folders are used meanwhile. |
| **Online: "sign‑in expired"** | Click **Sign in** again. |
| **Online is slow** | The first rolls in a genre download new captures (a few hundred KB each). Rolls you've had before load from the download folder. |
| **The standalone forgot my audio device** | Choose it once more under **SETTINGS** (top right). It's saved as soon as you change it. |
| **The MIDI footswitch does nothing** | Enable the MIDI input device under **SETTINGS** (top right) (standalone) or route MIDI to the plugin (DAW). |

---

## 19 Tips

- **Lock Gain + Cab** and roll to audition pedalboards around one amp.
- **Lock FX** and roll to hear the same pedalboard through different amps.
- **Chaos 0** with one genre is a fast way to compare similar amps.
- **ALL FX off + Online Random** is a quick tour of TONE3000's amp captures, dry.
- **Ambient + a Space Folder** of halls and plates gives instant big, lush tones.
- Double‑click **DELAY** a few times to find a delay that sits with your riff.
- Map a **MIDI footswitch** and keep rolling while you play.
