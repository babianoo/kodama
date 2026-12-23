# The ideas for later: how to build them (2026-12-23)

A plan for everything in [ideas.md](ideas.md), from reading the code and one measurement of voice detection. Nothing here is built yet.

## Short answer
- **Build voice detection first.** Finding where a line starts and ends is what automatic transcription, the overlay and live subtitles all stand on. Without it, each of them transcribes the wrong part, only faster.
- **It works, and costs next to nothing.** The model whisper.cpp uses is 885 KB, so it can be built into the app with nothing to download. It checks 30 seconds of audio in about 0.2 s.
- **Loud music is its limit,** as it is whisper's. When it finds nothing, the capture falls back to today's fixed length.
- **Live subtitles are realistic on a GPU.** On the GTX 1050 Ti a line takes 0.9 s, about 5 times faster than it's spoken. On a CPU alone, the default model barely keeps up and `small` does.
- **"Live" means a second or two after a line ends,** not while it's being said.
- **The overlay goes on Windows first.** On Wayland it needs a surface FLTK can't make, and GNOME doesn't allow it at all.

## The order

| Step | What | Ideas it covers | Size | Needs |
|---|---|---|---|---|
| 1 | Clearer words and switches | Anki desktop app, which model, translation switch | small | |
| 2 | Translate without a key | MyMemory in the capture window | small | |
| 3 | Find the line | Select the line, not the last 8 seconds | medium | |
| 4 | Transcribe at once | Transcribe as soon as the capture opens | small | 3 |
| 5 | First-start guide | Show how it works | medium | 1, 4 |
| 6 | One-line overlay | The capture shortcut as an overlay | large | 3, 4 |
| 7 | Live subtitles | Live subtitles, in a window, then the overlay | large | 3, 6 for the overlay |
| 8 | Sombrero | A sombrero for the logo | small | a drawing |

Steps 1 to 5 answer most of what the tester ran into, and would make a good beta on their own. Steps 1, 2, 3 and 8 don't depend on each other.

## What was measured
Silero VAD 6.2.0 through the whisper.cpp in `external/` (1.9.5), on one CPU thread of a cloud machine.

**Speed.** 30 s of audio took 0.2 s. Fed in pieces of 0.1 s, as live subtitles would, no piece took over 0.9 ms, and the result was the same as for the whole clip.

**Finding the last line.** 120 made-up captures of 30 s for each row: Japanese lines read aloud (FLEURS, median 4.5 s), 0.3 to 2.5 s of nothing after the last one, and jazz under them. "Found" means both ends within 0.4 s.

| Music | Lines 0.8–2 s apart | Lines 0.4–0.8 s apart |
|---|---|---|
| none | 96% | 98% |
| 10 dB quieter than the speech | 97% | 83% |
| 5 dB quieter | 93% | 79% |
| as loud as the speech | 63% | 55% |
| 5 dB louder | 25% | 33% |

- **Today's fixed 8 seconds** hold the whole line in 73 to 81% of these, but start where the line does in only 4 to 17%.
- **A pause of 0.3 s should end a line.** With 0.5 s, lines close together were joined: 75% instead of 98% without music.
- **Music alone** was taken for speech in 3 of 26 clips.

**What this doesn't show.** The speech was read aloud, and the lines were cut at pauses the same model found, so the numbers without music flatter it. Shouting, effects and anime music weren't tried. Step 3 starts with a check on real episodes.

## Step 1: Clearer words and switches

**Say that cards need the Anki desktop app.**
- README "Setting it up" and "How cards get into Anki", and the help window's *Getting started* and *Making cards*: Anki's desktop app, not AnkiWeb alone. Cards synced from it can be reviewed anywhere, and everything but cards works without it.
- `anki_connect.cpp:45`, the "Anki isn't answering" error: say it there too. Settings > Anki and the card window both show it. The Anki page is full, so there's no room for a line of its own.
- While in the README: its introduction still describes three shortcuts, from before the screen's was joined to the capture's. There are two.

**Say which whisper model to take.**
- `WhisperModel` gets a `note`, shown as a second, grey line in each row of Settings > Speech-to-Text. The rows grow from 34 to about 48 px, which fits. There's no room beside the name: `large-v3-turbo-q5_0` nearly fills it.
- The words, from [the tests](transcription-tests.md):
  - `large-v3-turbo-q5_0`: "Recommended"
  - `large-v3-turbo`: "The same, uncompressed: about as accurate, slower, 3 times the download"
  - `medium`: "About as accurate as the recommended one, 3 times the download"
  - `small`: "For slow computers. Misses harder words"
  - `tiny`, `base`: "Too inaccurate for Japanese"
- The recommendation is the same with or without a GPU, so it doesn't need to look for one.

**Show the translation switch.**
- A thin row above the capture window's two panels, with **Translate automatically** over the right one. Step 4 puts **Transcribe automatically** over the left one.
- It's the same setting as in Settings > General (`api.auto_translate`). The settings window only reads that when it's made, so it has to follow changes too.
- On the Screen half as well.

## Step 2: Translate without a key
- New `core/translator.h`: which service to use (DeepL with a key, MyMemory without) and one function that calls it. `LookupPanels` uses it in place of `deepl_translate()`.
- Pressing **Translate** without a key uses MyMemory instead of showing the "needs an API key" dialog. The panel says "Translated by MyMemory", so nobody judges DeepL by it.
- **Not automatically.** `auto_translate` is on by default and does nothing without a key. If MyMemory simply took over, everyone without a key would start sending each line they capture to it after an update. It gets its own setting, `auto_translate_mymemory`, off at first, which the switch from step 1 sets when there's no key.
- When the day's characters are used up, say so once in the panel and stop translating by itself until the next day.
- README: "the capture window doesn't use it" goes.
- *Tests:* which service is picked for which settings.

## Step 3: Find the line

**First, a check on real shows.** `tools/find_lines.cpp`, like `tools/read_text.cpp`: takes an episode's audio and its subtitles, pretends the shortcut was pressed 0.3 to 2.5 s after each line, and prints how often the selection matches. The three shows from the transcription tests are the ones to run it on. The pause, the threshold and the padding are set from that, not from the table above.

*Go on if* it holds the whole line at least as often as the fixed 8 seconds, on the quiet lines. If not, fix that before anything is built on it.

**The parts**
- `core/voice_detector`: loads the model and gives a probability of speech for every 32 ms. whisper.cpp can read a model from memory, so it's built into the program.
- `core/line_finder`: turns those into lines. No audio or model in it, so it can be tested with made-up numbers. It starts a line at 0.5, ends it after 0.3 s below 0.35, adds 0.25 s on each side, drops what's under 0.25 s, and cuts one over 10 s at its quietest point. It works on a stream, so step 7 uses it as it is.
- `Capturer::take()` runs it on the last 30 s, on a thread, while the screenshot is taken. That takes a tenth of a second or more anyway, so little time is added.

**What the user sees**
- The capture opens with the last line selected. One that has just begun when the shortcut is pressed (under about 1 s) is skipped for the one before.
- Every line found is marked faintly on the waveform. **Clicking one selects it, Shift+click extends to it.** A click does nothing today, so nothing is lost. This is what makes a wrong guess cheap.
- Settings > Recording: **Select the last line said**, on, with "Selected at first" kept as what's used when no speech is found.

**What has to change underneath**
- `selection_seconds` counts back from the end, and it's in `Capture`, `AudioPane::open()` and the stash. All of them need a start and an end.
- Stash: `stash.json` gets `selection_begin` and `selection_end`, and still gets `selection_seconds`, so an older Kodama can read it. Lines stashed before open as they did.
- Stashed lines are then transcribed from the right part, with nothing more to do.

*Tests:* `line_finder_test`, a `voice_detector_test` on whisper.cpp's own sample clip, and `stash_test` for old and new files. Silero's licence (MIT) goes in `THIRD-PARTY-NOTICES.txt`.

## Step 4: Transcribe as soon as the capture opens
- `AudioPane::shown()` already loads the model at that point. With the setting on, it transcribes instead.
- **Only on the Audio half.** On Screen it waits until the user switches, so a visual novel's reader doesn't pay for whisper on every line.
- **Without a model, a note, not a dialog.** `transcribe()` shows one, which would pop up on every capture.
- **Changing the selection has to be able to interrupt it.** Transcribe is greyed out while it runs, so on a CPU a wrong guess would cost 4 s. Enter with another selection should stop it and start again.
- Off after an update, since it takes the GPU from a game. The guide in step 5 offers it, ticked if there's a GPU.

## Step 5: First-start guide
Four short pages in one window, each doing the thing rather than explaining it:

1. **The model:** a Download button for the recommended one, with its progress. `ModelDownloader` keeps going if the guide is closed.
2. **The shortcuts:** both, shown as keys, with a box to change them. On Linux, the commands to bind, with Copy.
3. **Try it:** "Play something, then press the shortcut." It ticks itself off when a capture opens, and points to the red dot if nothing is being recorded.
4. **Optional:** transcribe automatically, translation (a DeepL key or MyMemory), Anki.

- Skip is on every page, and the help window can open it again.
- **It must not appear for people who are updating.** `general.guide_seen` is false without a settings file. `convert()` sets it to true for a file that doesn't have it.
- The main window's shortcut hints go after the first search today. They should stay until the first capture.
- *Tests:* there's no settings test yet. This needs one: no file, an old file, a new one.

## Step 6: One-line overlay

**What it does.** With **The capture shortcut shows: a window / a subtitle**, the shortcut finds the line, transcribes it and shows it at the bottom of the monitor with the focus, with the translation under it if that's on. It goes after 6 s, or longer for a long line.

**Getting to a lookup or a card: press the shortcut again.** While the overlay is up, a second press opens the capture window on that line, already transcribed. It works in a game and from a controller, where there's no mouse to click with. A click does the same. `Capture` already takes a transcript, since stashed lines need it. The cost: another line caught within those seconds opens the window instead.

**Windows**
- A borderless FLTK window that's topmost and never takes the focus (`WS_EX_NOACTIVATE`, `WS_EX_TOOLWINDOW`).
- **Out of the screenshots:** `SetWindowDisplayAffinity` with `WDA_EXCLUDEFROMCAPTURE` keeps it out of what GDI copies, on Windows 10 2004 and later. It also hides it from OBS and screen sharing, which the README should say. Before 2004, it's hidden for the moment a screenshot takes.
- **Exclusive fullscreen:** nothing can be drawn over it. `SHQueryUserNotificationState` tells when a game has the screen to itself, and the capture window opens as it does now.

**Linux**, as its own piece of work after Windows:
- Hyprland, Sway and KDE have a protocol for this, `wlr-layer-shell`. FLTK can't make such a surface, so it's made by hand, the way `clipboard.cpp` works beside FLTK: draw the text into an FLTK image, copy it to the surface, take clicks.
- X11: an ordinary window kept on top.
- GNOME on Wayland has no such protocol. The setting is greyed out there and says why.
- grim and KWin can't be told to leave it out, so it's hidden for the capture's own screenshot, and the ones every few seconds pause while it's up.

## Step 7: Live subtitles

**A window first.** The tester would rather have that, on a second monitor. It works the same on every desktop, and has none of the overlay's problems.

**What it does.** A button in the main window starts it. Lines appear as they're said, newest at the bottom, with the translation under each if that's on. Selecting a word looks it up in a panel beside them. Each line can be opened in the capture window, for a card.

**How**
- `AudioBuffer::read_since(position)`: what's new since the last call. It's called on the UI thread a few times a second. That thread is the only one allowed to touch the buffer, since changing its length replaces it. When nothing plays, Windows sends nothing at all, so it has to add the silence itself, as `snapshot()` does, or the last line would never end.
- `voice_detector` and `line_finder` from step 3, on the stream. The resampling to 16 kHz has to carry on from one piece to the next, which `resample()` doesn't do yet.
- `ui/live_transcriber`: a queue of finished lines, one at a time through the shared model.
- **Captures go first.** `SharedTranscriber` lets whoever comes next have the model, so a capture could wait behind several live lines. It needs a priority: a capture stops the live line being transcribed, which goes back in the queue.
- A capture of a line that's already there opens with its transcript, at no cost.

**Keeping up.** From the tests, for a line of 4.7 s, plus the 0.3 s of silence that ends it:

| | Shown after the line ends | Of the time it's said in |
|---|---|---|
| Default model, GTX 1050 Ti | about 1.2 s | 0.2 |
| `small`, i3-12100F | about 1.3 s | 0.2 |
| Default model, i3-12100F | about 4.7 s | 0.9 |

- The third is too tight: any faster dialogue and it falls behind. So the window measures it. When more than 3 lines wait, it drops the oldest and says once that `small` would keep up.
- Not measured: the same while a game or a 4K video uses the GPU. The model also holds about 1.3 GB of video memory all the while.

**Translation.** Off at first here, even with a key. DeepL's free 500,000 characters a month go far: at a guess of 5,000 characters an episode, about 100 episodes. MyMemory's few thousand a day don't last one, so it isn't offered.

**Memory.** The last 50 lines keep their audio and a screenshot, for cards. Older ones keep only their text, and all of it goes when the window closes, as the help window promises.

**Then in the overlay,** with step 6's window showing the last line or two. On Windows only at first: on Linux it would be in every screenshot, and hiding it every 3 s would flicker.

## Step 8: A sombrero for the logo
- Typing "spanish" anywhere in the settings window that isn't a text field. An invisible widget can take the keys, as `SpaceKey` does in `capture_window.cpp`.
- The two small drawings (light and dark) in `resources/logo/`, through `make_logo_h.py`, and on Windows an `.ico` for the taskbar. **The drawing is the real work:** it has to read at 16 px.
- `general.hat` keeps it, so it's still there next time. Typing it again takes it off.
- **On Wayland there'd be nothing to see.** The logo is only in Windows' title bar, and the taskbar's icon comes from the `.desktop` file. Showing the acorn beside the main window's greeting while it wears the hat would fix that.
- To check first: that FLTK changes the icon of a window that's already open.

## Decided unless you say otherwise
1. **MyMemory never translates by itself** until it's ticked, since it sends what's heard to a third party.
2. **Transcribing at once is off for people updating,** and offered in the guide.
3. **Live subtitles come as a window first,** then as an overlay.
4. **The overlay is Windows first,** then Hyprland, Sway, KDE and X11. Never GNOME on Wayland.

## Still to check
- **The line finder on real episodes:** step 3's first task, and the one result that could change this plan.
- **Live transcription with a game running,** on the 1050 Ti.
- **Where the tester is:** Windows or Linux decides how soon they'd see step 6.
