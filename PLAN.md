# Plan: the rolling audio buffer

The main feature of Kodama, and the selling point for the startup
class. It grew out of the "rolling audio buffer" experiment in Japanese
Helper, and takes ideas from Yomitan and from mining cards with mpv +
mpvacious.

**Status (November 2026): phases 1–7 work on Linux and Windows.** On
Linux with PulseAudio or PipeWire, and grim or the screenshot portal
for screenshots; on Windows with WASAPI loopback, `RegisterHotKey` and
GDI. What's still to check on Windows by hand is listed under "Windows"
below.

## What the user does

1. They're watching something: an anime in mpv, a YouTube video, a stream.
   The app runs in the background and always keeps the last N seconds of
   **what the computer plays** (not the microphone). N is a setting,
   e.g. 20, 30 or 60.
2. They hear something they didn't catch and press the **hotkey**. Two
   things are captured at once:
   - a copy of the audio buffer, which stops scrolling while they work on it
   - a **screenshot**, taken right then
3. A window opens with a **waveform** of the buffer. The last few seconds
   are already selected. They can drag the start and end, **play the
   selection back** to check it's the right line, and press Enter.
4. Only the selection goes to whisper. The **transcript** appears in the
   window.
5. They select any part of the text (kanji, kana, a whole word) and it's
   **looked up** right away, Yomitan-style.
6. Optional: **add to Anki**. The card gets the word, reading, meaning, the
   sentence, the selected **audio clip**, and the screenshot, which they
   **crop** to just the video (useful when the video isn't fullscreen and
   the screenshot also has the browser or desktop in it).

The quick path is: hotkey → Enter → read. Everything else is there for
when it's needed.

## What already exists

- `Recorder` (src/core/recorder.h): records the microphone into memory,
  16 kHz mono floats, at most 30 s, start to stop. Used by the search
  bar's mic button. Its audio thread already follows the right rules
  (memory set aside up front, no locks or allocations).
- `Transcriber` (src/core/transcriber.h): whisper.cpp off the UI thread,
  model loaded ahead of time, can be cancelled. Can be used as is.
- Jisho, DeepL and MyMemory lookups (src/core/), history, settings, the
  whisper model downloader.
- In japanese-helper/ (the old project): AnkiConnect `anki_get_decks` and
  `anki_add_note` (src/api.cpp), and a GDI screenshot (src/ocr.cpp). Its
  "global" hotkey is an FLTK handler, so it only works while the app has
  focus; that part has to be redone.

## Phases

Phases 1–5 are the demo. Phases 6–7 make it the mpvacious replacement.

### 1. Always-on buffer of the computer's audio

New `AudioBuffer` in `src/core/audio_buffer.{h,cpp}`. `Recorder` stays as
it is for the mic button.

- miniaudio `ma_device_type_loopback` on WASAPI records the default output
  device. miniaudio follows the default device when it changes (e.g.
  headphones plugged in).
- A ring buffer: the audio thread writes in a circle, and a counter of
  frames written only ever goes up. Like `Recorder`, it's allocated once
  and the audio thread never locks or allocates.
- Holds N seconds **plus a couple of seconds of margin**. Then `snapshot()`
  can copy the last N seconds while the audio thread keeps writing into
  the margin, without a lock.
- Keep the ring logic in a small class of its own, so it can be tested
  without an audio device.
- Watch out: **WASAPI loopback delivers nothing while nothing plays.**
  Without handling that, "the last 30 seconds" means the last 30 seconds
  of sound, not of time. The fix: note the time of each callback, and
  write silence for any gap.
- Sample rate: see the open questions. The simplest choice is 16 kHz mono,
  which is what whisper wants. 48 kHz mono gives the Anki clips better
  sound and is resampled for whisper.
- Memory: 60 s at 48 kHz mono floats is about 11.5 MB. Fine.

Done when: it runs from startup, `snapshot()` returns the last N seconds,
and silence shows up as silence.

**Linux: done.** It records the default output's monitor device through
PulseAudio (PipeWire's PulseAudio server works too), and checks every 3 s
whether the default output changed, moving to the new one. The ring is
`SampleRing` (src/core/sample_ring.h) with `GapDetector` for the silence,
tested in tests/sample_ring_test.cpp. `Capturer` (src/ui/capturer.h)
runs it from startup; Settings > Recording turns it on or off and sets the
length.

**Windows: done.** `ma_device_type_loopback` on WASAPI, which miniaudio
moves to the new default output by itself, so `follow_default_output`
does nothing there. WASAPI sends nothing while nothing plays, so two
more things count that time as silence: the `GapDetector` is started
when recording starts (otherwise a quiet start would vanish once the
first sound came), and `snapshot()` adds the silence since the last
chunk (otherwise a capture taken during a pause would end at the last
sound, not now). Tried with an inaudible tone: it lands where it was
played, with the quiet before and after kept as silence.

### 2. Global hotkey

New `src/ui/global_hotkey.{h,cpp}`.

- Windows: `RegisterHotKey` on the main window's HWND (`fl_xid`), and
  catch `WM_HOTKEY` with `Fl::add_system_handler` (FLTK 1.4).
- The key combination is a setting. Registering fails if another app has
  it, so that has to be reported, not ignored.
- Linux (X11: `XGrabKey`; Wayland: the GlobalShortcuts portal) can wait.
  Kodama is Windows-first.

Done when: pressing it from any app (mpv, a fullscreen browser) opens the
capture window.

**Linux: done, differently.** Wayland lets no app grab a key, so the
desktop owns the shortcut: the user binds a key to `kodama --capture`
(e.g. `bind = SUPER, A, exec, /path/to/kodama --capture` in
hyprland.conf), which passes the press to the running app through a
socket in `$XDG_RUNTIME_DIR`. Settings > Shortcuts shows the command with
the right path. This works on X11 desktops too, so no `XGrabKey` was
needed.

**Windows: done, a little differently.** `RegisterHotKey` on a hidden
message-only window of its own instead of the main window's HWND: the
capturer starts before the main window exists, and a window's messages
still arrive during Windows' own message loops (e.g. while a window is
dragged), where thread messages are lost. The key is a setting
(src/core/shortcut.h, tested), `Win+Alt+C` by default: nothing on
Windows 11 uses it, and it has no AltGr in it, which types letters
like ć in some layouts. Settings > Shortcuts takes a new one from the keys
pressed in its box, and pauses the old one meanwhile. A key that's
taken is reported there. `kodama --capture` works on Windows too,
by posting to that window, and a second copy of the app is told the
first one has the shortcut.

Showing the capture window wasn't enough on Windows: over a borderless
fullscreen game it opened behind it. `bring_to_front`
(src/ui/bring_to_front.h) asks for the foreground, and keeps the window
topmost while the app it opened over is. A game in exclusive fullscreen
minimizes instead, as it does on Alt+Tab. On Linux the compositor
already brings a new window to the front.

### 3. Capture window: waveform, selection, playback

New `src/ui/capture_window.{h,cpp}` and `src/ui/waveform.{h,cpp}`.

- Waveform widget: for each pixel column, the min and max sample in that
  slice, drawn as a vertical line. Recomputed only on resize, since the
  snapshot doesn't change.
- Selection: drag on the waveform to make one, drag its edges to adjust.
  It opens with the last ~8 s selected (a setting, maybe).
- Playback: a miniaudio playback device that plays the selection, with a
  moving playhead. Space plays and stops.
- A time axis in seconds, ending at "now".
- Enter (or a Transcribe button) moves on to phase 4.

Done when: you can select a line, hear it, and adjust the edges.

**Done** (no platform code): src/ui/waveform.h, src/ui/capture_window.h
and src/core/clip_player.h.

### 4. Transcribe the selection

- Resample the selection to 16 kHz if the buffer isn't, and hand it to
  `Transcriber` on a worker thread, the way `MainWindow::start_recording`
  does.
- Shown in the same window, below the waveform, in a text widget whose
  text can be selected.
- Load the model at startup or on the first hotkey press, so the first
  transcription doesn't also wait for loading. (Keeping a large model
  loaded uses memory all the time, which is a tradeoff to look at.)
- Later: return whisper's segments with their timestamps instead of one
  string, so a sentence can be matched to its audio.

Done when: hotkey → Enter shows the right text, and Esc cancels.

**Done** (no platform code). The model starts loading when a capture
opens. `SharedTranscriber` (src/ui/shared_transcriber.h) keeps one model
in memory for both the mic button and captures. Whisper's segments with
timestamps are still to do.

### 5. Look up what's selected

- When the mouse button is released over selected text, search for it
  with the existing Jisho code, and show the result in a panel next to
  the transcript.
- Jisho handles some inflected forms (食べた → 食べる), not all.
- **Since replaced by a dictionary on the computer**: Jitendex, shipped
  with the app as `jitendex.kdict` (src/core/dictionary.h, made from its
  zip by src/core/dictionary_import.h at build time and by the app when
  it updates). A selection is looked up as written and as every
  dictionary form it could be an inflection of (src/core/deinflect.h),
  and if all of it isn't a word, ever less of its end is tried
  (src/core/word_lookup.h). Jisho is only asked when there's no
  dictionary file or it has nothing. A card gets the dictionary's whole
  entry as HTML (src/core/structured_content.h, written from the format's
  schema, not from Yomitan's GPL code) unless the Meaning box is edited.
  The dictionary's licences (CC BY-SA 4.0; JMdict's asks for updates and
  credits on a screen of their own) are why the app checks its age at
  every start (src/ui/dictionary_updater.h) and has Settings > Sources.
  Not done: pictures in entries. Word audio: see phase 7.
  Pitch accent: Kanjium's accents.txt (CC BY-SA 4.0) is shipped as
  `pitch_accents.kpitch`, made at build time (src/core/pitch_accent.h,
  tested, with the morae and high/low pattern of a downstep). Lookups
  draw it in the reading's place: a brick-red line over the high morae
  and under the low ones, a stroke where it changes, and the downstep
  beside it, e.g. なやむ [2] (src/ui/wrapped_text.h's TextStyle::pitch).
  The line covers the word alone, except that an odaka word ends in a
  step down to a short low stub, where a particle would drop, so it
  doesn't look heiban (橋 [2] against 端 [0]). Cards get the same
  drawing in a "Pitch accent" field (CardPart::PitchAccent), as spans
  with borders and inline styles (pitch_accent_html() in
  src/core/card_format.h); the card window's Pitch row shows it drawn on
  the reading as it's typed, with an On the card box. A Kodama note type
  from before gets the field only when the user says, as with word audio
  (add_kodama_fields()).
- Ignore selections that are only punctuation or spaces.

Done when: selecting a word shows its reading and meaning. **This is the
demo.**

**Done** (no platform code). Spaces and punctuation around the selection
are dropped first (src/core/lookup_text.h, tested). Also added:
Translate (Ctrl+T) shows the whole line's DeepL translation in the same
panel, using the DeepL key from Settings > General.

### 6. Screenshot at the hotkey, and cropping

New `src/core/screenshot.{h,cpp}` (Windows) and `src/ui/crop_view.{h,cpp}`.

- Taken **at the moment the hotkey is pressed**, before the capture window
  opens and covers anything.
- Capture the whole monitor the foreground window is on, so the crop can
  pick the video out of anything on it.
- Start from the GDI capture in japanese-helper/src/ocr.cpp (fixed: it
  currently captures from the corner to the mouse position). Test it on
  YouTube in a browser and on mpv. If video comes out black, which GDI
  does with some hardware-accelerated video, switch to DXGI Desktop
  Duplication.
- DRM-protected video (Netflix and the like) comes out black whatever the
  method. That's the platform's choice, and the app doesn't try to get
  around it.
- Crop view: the screenshot scaled to fit, with a rectangle to drag and
  resize. **The last crop is remembered**, since the video is usually in
  the same place the next time.
- Saved as JPEG (or WebP) to keep the Anki collection small:
  `stb_image_write`, one header like miniaudio, does JPEG.

Done when: the screenshot shows the video, not a black box, and the crop
is kept between cards.

**Linux: done.** grim takes the screenshot (on Hyprland, of the monitor
`hyprctl` says has the focus), which is only on wlroots desktops.
Elsewhere (KDE, GNOME, X11) the XDG Screenshot portal does, over sd-bus,
non-interactive: it saves a PNG of all the monitors (KDE and GNOME put it
in ~/Pictures), which the app reads with libpng and deletes. On KDE that
takes about 1.9 s for 5760x2160, nearly all of it the portal, so on KDE
KWin is asked first, straight (org.kde.KWin.ScreenShot2,
CaptureActiveScreen): it writes the focused monitor's pixels to a pipe,
which takes about 30 ms for 3840x2160. The portal is what's left when
KWin says no. Two changes from the plan:
JPEG goes through libjpeg-turbo, which FLTK already uses, instead of
`stb_image_write` (fetching stb as a new submodule was blocked in the
session that built this; either works), and the shrinking before saving
is a small averaging filter in src/core/image.cpp. The crop is kept as
fractions of the screenshot, so it still fits after a resolution change.

**Windows: done.** A GDI `BitBlt`
of the monitor with the foreground window, in real pixels, since FLTK
makes the app per-monitor DPI-aware when its first window opens. About
30 ms for 1920x1080. Still to try: video in a browser and in mpv, to
see whether any comes out black, which would mean DXGI Desktop
Duplication. The crop view and JPEG code are shared.

### 7. Add to Anki

New `src/core/anki_connect.{h,cpp}`, ported from japanese-helper's
src/api.cpp.

- AnkiConnect at `http://127.0.0.1:8765`: `deckNames`, `modelNames`,
  `modelFieldNames`, `addNote`. `addNote` can take the audio and picture
  as base64 and store them, so no separate upload step.
- Settings say which deck, which note type, and which field gets what
  (word, reading, meaning, sentence, audio, image), like mpvacious does.
- The audio clip is the selection from phase 3, as WAV (simplest: a
  44-byte header and the samples). Opus or MP3 later for smaller files.
- A card window: the fields filled in and editable, and the crop view.
  The card is added only when the user presses Add.
- If Anki or AnkiConnect isn't running, say so plainly.

Done when: a card shows up in Anki with sound that plays and the cropped
picture.

**Done** (no platform code), apart from adding a card to a running Anki,
which still has to be tried by hand: Anki wasn't open while it was
built, so only "Anki isn't open" was tested. Cards are tagged
`kodama`, and pictures are at most 480 px tall.

By default cards use Kodama's own note type
(src/core/kodama_note_type.h), so they look right without the user
making one: the sentence on the front with the word highlighted; the
word, reading, meanings, audio and picture on the back, in large
Japanese type. It's added to Anki through AnkiConnect's `createModel`
with the first card that uses it, and it styles the meanings' markup.
One an older version added to Anki is updated with the next card unless
the user changed it. Settings > Anki always offers it, and an empty
saved note type becomes it.

The user can pick another note type instead, and then the fields are
guessed from their names (src/core/anki_fields.h, tested). Each part is
formatted like the user's Yomitan cards (src/core/card_format.h): the
looked-up word highlighted in the sentence, `word【reading】`, the
meanings as a yomitan-glossary list marked up like Jitendex's (senses
grouped under part-of-speech badges, a gloss a line; the Meaning box
writes the parts of speech as a `[Noun]` line above their senses), then
`[sound:...]` and `<img alt="snapshot">`, in whichever fields the
settings say. Jisho has no pitch accents, word audio, conjugations or
example sentences, so those parts of a Yomitan template stay empty.
(Pitch accents and word audio have since come from Kanjium and the
user's word audio sources, see phase 5 and below.)

**Even loudness (December 2026).** The buffer records what the computer
plays, so a clip was as loud as the player's volume: measured with
ffmpeg's ebur128, Kodama's cards were at -24.3 LUFS (median of 25; from
-35 to -17), against -16.1 for clips cut from the video file (mpvacious's
.ogg) and -17.5 for Yomitan's word audio, all mono. The card window now
brings its clip to -16 LUFS (src/core/loudness.h: BS.1770's measure, at
most +20 dB, a lookahead limiter holding peaks under -1 dBFS), before
Play, so what's heard is what the card gets. On 15 of the old clips it
measures as ffmpeg does to 0.1 LUFS and gives -16.0 to -16.9. The stash
keeps the clip as recorded. Settings > Anki can turn it off
(`anki.even_loudness`).

**Word audio (December 2026).** Cards can get the word said on its own,
in a field of its own (`Word audio` in the Kodama note type, guessed
from names like `ExpressionAudio` in others), and next to 悩む【なやむ】
when they share one, like Yomitan's `{audio}`. Kodama ships no
recordings. src/core/word_audio.h fetches one when the card window
opens, and again when the word or reading is edited, from:

- a URL the user sets, with `{term}` and `{reading}`, as Yomitan's Custom
  URL source takes. It may answer with the audio or with Yomitan's
  `audioSourceList` JSON, so a Yomitan local audio server works as it is.
- JapanesePod101, only when ticked in Settings > Anki (off by default).
  The recordings are theirs with no licence, which was the reason to
  wait; the low-risk way chosen is: opt-in, named in the UI and in the
  credits, never bundled, and failing quietly if they block it. Revisit
  before Kodama is sold, if it ever is. For a word it lacks it sends a
  recording saying so (52,288 bytes), which is told apart by its SHA-1.

The file is stored as it came, named by its SHA-1 so each recording is
stored once. The card window plays it (miniaudio's MP3, WAV and FLAC
decoders, now built in). Adding the field to a Kodama note type made
before this is a schema change that makes Anki's next sync one-way, so
the card window asks first, at the first card with word audio.

### Windows

Done (November 2026), and tried on Windows 11 with MinGW and vcpkg
(x64-mingw-static). Building takes libjpeg-turbo (vcpkg's
`libjpeg-turbo`, or MSYS2's `mingw-w64-x86_64-libjpeg-turbo`) for CMake
to find, but an FLTK built with its bundled libjpeg puts that one's
headers first, and the app then uses it. The two declare
`jpeg_mem_dest`'s size differently, which src/core/image.cpp allows for.

On Windows the app is built as a GUI program, so neither starting it nor
`kodama --capture` opens a console window. The README also describes
a portable static build in `build-dist/`, aimed at AVX2 CPUs instead of
the build machine's own (`GGML_NATIVE=OFF`), so the `.exe` can be sent
to other people. It has the same icon as japanese-helper.

Zip download → normal installer (December 2026): `installer/` makes a
per-user Inno Setup installer from that build, for the testers, as
README.md ("The Windows installer") describes. It ships the GPU build:
testers' PCs mostly have a GPU, which transcribes about 5 times faster,
and on one without a Vulkan driver the installer adds the Vulkan loader,
so the app still starts and transcribes on the CPU (tried with
`VK_LOADER_DRIVERS_DISABLE=*`: Settings says "none found"). It also
ships the Visual C++ runtime, which Microsoft's `onnxruntime.dll` needs
and a fresh Windows lacks. Not code-signed, so SmartScreen may warn
before a downloaded copy runs ("More info", then "Run anyway").

Still to try by hand:

- A capture of a real line, with sound playing: the waveform, the
  transcript, and a card in a running Anki. On Linux all of it works,
  cards included (tried by hand, November 2026).
- Screenshots of video in a browser and in mpv: if any is black, switch
  to DXGI Desktop Duplication.
- Plugging in headphones while it records, to see miniaudio follow the
  new default output.

### Later

- Local dictionary (JMdict) with deinflection: works offline, is faster,
  and allows Yomitan-style lookup by hovering instead of selecting.
- Whisper segment timestamps, so selecting a word can pick its sentence
  and that sentence's audio by itself.
- Linux: a faster screenshot than the portal's on GNOME, e.g. taking it
  on a thread and opening the capture window before it's done, once it's
  clear when the portal has grabbed the screen. GNOME and X11 through the
  portal are untried.
- Running in the background: a tray icon, closing to the tray. Starting
  with Windows is the installer's choice for now, and opens the main
  window.

### Possible: dictation mode ("type what you heard")

An optional mode, off by default, for people who want to practise
listening instead of only reading the transcript. Not built yet.

Why: the quick path (hotkey → Enter → read) skips the part where the
user tries to hear the line, and that struggle is where listening
practice happens. Learners also tend to feel they've learned more from a
smooth answer than they have. This keeps the struggle in, the way a
tutor gives hints instead of answers. It also answers the obvious
question in the pitch: "doesn't this remove the learning?" The app
removes the busywork (rewinding, retyping, filling in cards), not the
listening.

How it works, after phase 4:

- The transcript stays hidden. The user plays the selection as many
  times as they like and types what they heard in hiragana (with the
  Windows IME).
- Enter checks it against whisper's transcript and shows both, with the
  parts that differ highlighted. Then the window works as usual: lookup,
  add to Anki.
- A key to give up and show the transcript without typing anything.

Things to solve:

- Whisper writes kanji, so the transcript has to be turned into kana
  before comparing. That needs readings for the words: a tokenizer with a
  dictionary (MeCab or Sudachi), or the JMdict work above. This is the
  biggest part.
- Compare loosely: katakana and hiragana count as the same, and
  punctuation, spaces and ー vs. a vowel are ignored.
- Whisper is sometimes wrong, especially on anime. So it shows the
  differences rather than marking the answer wrong, and the user decides.
  A mismatch can mean whisper misheard.
- Maybe later: keep a score, or add a card on a miss.

### 8. Read game and VN text (OCR)

For games and visual novels, where the line is on screen, not (only)
heard. PaddleOCR's PP-OCRv6 small models through onnxruntime (comparison
below).

**Built (November 2026)**, on Linux; not yet built on Windows.
`TextReader` (src/core/text_reader.h) runs the two models; everything
around them that needs no model is in src/core/ocr_text.h, tested.

The screen is read with the capture shortcut, on the capture window's
Screen half (below). Screen reads the screenshot as it's shown: the part
kept for the game, or
all of it. Dragging a rectangle reads that and keeps it for the game;
Whole screen forgets it. The models (about 30 MB, from PaddlePaddle on
Hugging Face at a fixed commit, SHA-1 checked) download the first time.

**One window since December 2026.** It began as a window of its own,
the capture window's twin. Now both shortcuts take the same capture (the
buffer's audio if it records, the screenshots kept while it played, one
taken now) and open the one capture window (src/ui/capture_window.h),
which has two halves to switch between at the top, or with F2: Audio
(`AudioPane`, the waveform and whisper) and Screen (`ScreenPane`, the
screenshots and OCR). The shortcut only picks which is shown first.

**One shortcut since December 2026.** The screen capture had its own
(`--read-screen`, `Win+Alt+X`, and controller buttons) until the two
merged: the capture shortcut opens on the half last switched to
(`buffer.capture_half`, saved), so someone playing a visual novel
switches to Screen once. Settings files of version 1 give the screen's
controller buttons to the capture if it had none; `--read-screen` still
captures, so a key bound to it doesn't start a second copy. Each
half has its own text, lookups and translation (a `LookupPanels` each),
and a green dot on the other half's switch says it has text.

- **Reading the kept screenshots.** Under the screenshot, a row of those
  kept every few seconds (the card window's `FrameStrip`): clicking one
  reads it instead, for a line that was already gone when the shortcut
  was pressed. Each one's text is kept until the rectangle changes. The
  kept ones are at most 1080 px tall and JPEG at quality 90, so whether
  they read Japanese as well as the sharp screenshot is untried, most of
  all small text on a 4K screen, which they halve: `read_text` on
  shrunk JPEG copies of the 22 test screenshots would say.
- **Audio on cards of the screen.** A card takes the text and word of
  the half shown, and the audio selected on the waveform either way: a
  visual novel's voice line, selected after switching to Audio. The card
  window has a box to leave the audio out and a button to hear it. A card
  of the screen starts with the box as the last one had it
  (`anki.screen_card_audio`, on at first), since a game without voices
  only has music to give. Its picture starts as the screenshot that was
  read.
- **Reading ahead.** A capture opened on Audio reads the screen in the
  background, so switching shows the text at once, but only once the
  models are downloaded (a capture of a video shouldn't download them),
  and its translation waits until the half is shown, so nothing goes to
  DeepL for a screen never looked at. Whisper never runs ahead: it waits
  for Enter, and the model only starts loading when Audio is shown.
- With the buffer off, the capture shortcut still works, on Screen,
  without Audio.

`build/read_text <models folder> <png>...` reads saved screenshots, for
checking the OCR without the app: all 22 test screenshots read exactly
right, in 74 ms on average. Since the rules for the "next" arrow were
tuned on those same screenshots, a second game is the real test.

What changed from the plan below:

- Since a screen capture is only taken to read the screen, it reads all
  of it until a part is chosen, as the plan says, on any desktop.
- The game is known where the desktop says which program has the focus
  (`focused_app()` in src/core/screenshot.h): Windows and Hyprland. KDE
  and GNOME don't, so there one part is kept for all programs. KDE could
  say through a KWin script, which calls back over D-Bus; not done.
- On KDE the portal's screenshot of every monitor is cut down to the one
  with the focus: KWin names it, `kscreen-doctor -j` says where it is.
- The model's list of characters lacks 14 common kanji (凧, 侭, 涜 ...)
  and 331 rarer ones (呟, 躾 ...). Rendered and read back, most come out
  as another real kanji (凧 as 応) or nothing (呟), which can't be
  fixed afterwards; the few that come out as a Chinese form of
  themselves (躲 for 躱) are turned back.
- The "next" arrow is also read as a kana (と) after the last sentence,
  so a single character after the last 。！？ on the screen is dropped.

Why: the capture already has what it needs. The hotkey takes a
screenshot, and the crop view remembers a rectangle. Reading the text in
it gives the exact sentence, where whisper only guesses. In a voiced VN
the audio buffer also holds the voice line, so a card gets the sentence
from the screen, its audio from the buffer and the screenshot, with no
whisper at all. Same hotkey as for video.

How it works:

- The capture opens with the screenshot, and the text already read into
  the lookup panel. Enter accepts.
- With no crop yet, the whole focused window is read: detection finds
  the lines wherever they are, and full screenshots read as well as
  crops in the comparison. A crop is there to fix a capture that picked
  up too much (a menu, a HUD); dragging it reads again when the mouse is
  released. It's remembered **per game**, keyed by the focused window
  (`hyprctl` on Hyprland, the foreground window on Windows). Same
  pattern as the waveform's selection and the card's crop: remembered,
  shown, easy to change, never required.
- Everything runs on the computer, like whisper. The models come from the
  model downloader on first use. Screenshots aren't sent to a cloud OCR,
  which would break the privacy promise.

Two steps, two ONNX models:

1. **Detection** (`PP-OCRv6_det_small`, 10 MB): finds each line in the
   image. Its output is a map of how likely each pixel is to be text;
   threshold it, group the pixels into boxes, grow each a little.
2. **Reading** (`PP-OCRv6_rec_small`, 21 MB, with its character list):
   one line at a time, scaled to a fixed height, read left to right. Take
   the most likely character at each step, merge repeats, drop blanks.

#### The comparison (November 2026)

22 screenshots from one VN in its full-screen narration mode: single
lines and lines of three, already-read grey lines above the current one,
the "next" arrow, one furigana, a few lines over busy art, three whole
screens. Error rate is characters wrong, punctuation ignored; times on
the 8-core laptop, all threads, models already loaded. The script and the
correct text were in `testing/ocr-compare/` (git-ignored).

| Method | Error rate | Exactly right | Time per image |
| --- | --- | --- | --- |
| **v6 small detection + v6 small reader** | **0.8%** | **20/22** | **145 ms** |
| v6 medium detection + v6 small reader | 0.3% | 21/22 | 1.2 s |
| Detection + v5 server or v6 medium reader | ~0.5% | 20/22 | 3–5 s |
| Detection, lines cut into pieces + manga-ocr | 0.9% | 17/22 | 2.6 s |
| Detection + v4 Japanese-only reader | 3.5% | 9/22 | 1.3 s |
| Row-counting splitter + Paddle reader | 5% | 14/22 | 1.2 s |
| Row-counting splitter, pieces + manga-ocr | 13% | 10/22 | 1.2 s |
| manga-ocr on the whole crop | 50% | 4/22 | 0.3 s |

The small pair takes about 400 ms on one thread, and about 350 ms (930 ms
on one thread) for a whole 1867x1051 screen. Its two mistakes: 躲 for
躱, since the model is trained mostly on Chinese and picked the Chinese
form, and the "next" arrow read as `V`.

What it settled:

- **No manga-ocr.** It shrinks every image to a 224x224 square, so it's
  poor on wide lines, and still slower than Paddle's reader once the
  lines are cut into small pieces for it. That's several hundred MB not
  to download.
- **No hand-made line splitter.** Counting edges per pixel row dropped
  dim already-read lines and short last lines, even on one clean game.
  The detection model costs 10 MB.
- **The crop matters less than expected**, since whole screens read
  perfectly. Hence reading the whole window until the user crops.

Not covered yet: a dialogue box at the bottom of the screen, choice
menus, vertical text and other fonts, all from one game. A few
screenshots from a second game would check that this holds.

#### Things to solve

- onnxruntime. On Linux it's packaged. Microsoft's Windows DLLs are
  built with MSVC, so linking them from MinGW through onnxruntime's C
  API has to be checked first.
- **Only ever shrink before detection**, to at most 960 px on the long
  side. RapidOCR's default scales the *short* side up to 736 px, which
  made a 666x61 line crop about 8000 px wide and took 11 s.
- Detection without OpenCV: Paddle's reference code uses contours and
  rotated rectangles, but game text is horizontal or vertical, so
  grouping pixels into plain rectangles is enough. Small and testable.
- Reading order: horizontal lines top to bottom, vertical ones right to
  left.
- Chinese forms: a small table mapping the ones Japanese doesn't use to
  the Japanese ones (躲 → 躱), tested.
- The "next" arrow and similar icons: drop a stray Latin letter or
  symbol at the end of a line.
- Furigana: detection finds it as a small line of its own. Drop lines
  much shorter than their neighbours, or better, keep them as the
  reading.

### 9. Stash a line for later

From the midterm interviews: an N2 learner lets new words go while
watching, and only looks up ones heard several times "later after
finishing my episode". Stopping the show is what they avoid. For them a
capture has to wait until the episode is over, and the buffer is gone by
then.

What the user does:

1. While watching, they press the **stash shortcut** (Linux:
   `kodama --stash`; Windows: Win+Alt+Z by default). No window opens
   and nothing takes the focus. A short chime says it was kept; a lower
   one that it wasn't, e.g. with the buffer off.
2. After the episode, the main window's stash button shows how many are
   waiting. It opens the **stash window**: one row per line, newest
   first, with the time, the app it was heard in, its length and a
   thumbnail of the screenshot.
3. Opening one (double-click or Enter) shows it in the capture window
   with its own screenshot, exactly as a capture would have, so picking
   the line, transcribing, looking up and adding a card all work as
   before.
4. Adding a card from it removes it from the stash. So do Delete (one)
   and Clear (all) in the stash window, for lines only looked up.

How it's kept: the **whole buffer**, not only the last few seconds,
since the line isn't picked yet. Each stashed line is a folder in
`state_dir()/stash/`, named after the time it was taken:

    stash/20261111-210433/
      audio.wav        the buffer: 48 kHz mono, 16-bit
      screenshot.jpg   quality 95, since a card encodes it again
      thumbnail.jpg    for the list
      stash.json       time, app, rate, selection_seconds,
                       screenshot_error; written last, so a folder
                       without it is half-written and ignored

30 s of audio is about 2.9 MB, 120 s about 11.5 MB, so the window shows
how much space the stash takes. Nothing is deleted without the user
asking.

The chime plays through the same output the buffer records, so it ends
up in the buffer for the next 30 s; it's short and quiet, and comes
after the line. On GNOME the screenshot portal may show a dialog, which
interrupts; not solved yet.

**Transcribing when stashed** (Settings > Recording, off by default): right
after a line is saved, its selection (the end the capture window would
select) goes to whisper in the background, on the shared model, so the
capture window and the search bar wait their turn behind it. The
transcript is added to stash.json, the list shows it (or "Transcribing...",
or why it couldn't be), and opening the line shows it at once; Enter
transcribes again, e.g. after changing the selection. Off by default
because whisper then runs while the user is still watching: CPU, or the
GPU and its memory, taken from a game. Lines stashed while it was off
stay untranscribed.

**Possible: Transcribe All** in the stash window, for the lines that
weren't transcribed when stashed (the option was off, or the app quit
first). Not built yet. To decide first:

- **How much of each line**: the same as transcribing when stashed,
  whichever it is, so two lines in the list never mean different things.
  The selection (the last 8 s by default) is cheap and ready to be a
  card's sentence, but nobody checks it before it's transcribed, so a
  stash pressed late transcribes the wrong part. The whole buffer always
  has the line, but costs about three times as much per line, invites
  whisper to make up text over music, and is too long for a card unless
  whisper's segment timestamps (under "Later") split it into sentences
  that can be picked to set the selection.
- **What was transcribed**: stash.json would say which part, e.g.
  `"transcribed": {"from": 22.0, "to": 30.0}` in seconds, not only yes or
  no. Then Transcribe All skips the lines that are done, and lines
  transcribed the old way can be told apart if the part changes.
- **One at a time**: a queue that transcribes the lines in turn, not a
  thread per line all waiting for the model, each with its audio loaded.

### 10. Look and feel

Until now the app was only functional: FLTK's gtk+ scheme, grey, one
blue, Helvetica. For the prototype presentation (16 December 2026) it
gets a look, taken from the product persona the team described in the
entrepreneurship class: a smart-casual guy in a white shirt with rolled
sleeves, blue jeans, brown leather shoes, glasses and an earpiece. He's
easy to talk to, starts a conversation with anyone, in any language, and
is confident without being loud. The mockups are on a design canvas
(claude.ai/artifact/CVVHHVGCkBVteAzPfFa9tN).

- **Colours**, from what he wears: shirt white `#F7F4EE` for windows,
  white for fields and panels, denim `#2E4A6B` for main buttons and the
  selection, washed denim `#7C99BE` for the waveform, cognac `#9A5A2E`
  for the picked word and a card made, stitch gold `#D9A441` for small
  details, ink `#1E2633` for text. Light theme only for now.
- **Type**: IBM Plex Sans JP (SIL OFL), one family for Latin and
  Japanese, Regular and Bold. It has no italic: what was italic is
  regular and grey.
- **Shape**: 6 px corners, 1 px edges, no gradients or shadows. The
  shortcuts are shown next to what they do, as small keys.
- **Voice**: say what happened, then what to do. No exclamation marks,
  at most a light line now and then (おかえり), never in an error.
- **No logo yet.** The first idea (an earpiece mark) was dropped.

Steps:

1. **Foundation** (`src/ui/theme.{h,cpp}`): the palette as FLTK's
   background, input, text and selection colours; the fonts loaded at
   startup and put in place of FLTK's Helvetica, so every widget and
   every `FL_HELVETICA` gets them; FLTK's round and sunken box types
   redrawn flat and rounded, which restyles every button and field.
2. **Capture window**: the Audio/Screen switch, waveform, key hints in
   Play and Transcribe, white panels, a gold tint and a note for words
   whisper isn't sure of, cognac for the picked entry, "common" as a
   tag, Add to Anki as the main button.
3. **Add to Anki window**: word and reading on one row, the clip as a
   small waveform, the crop with the outside dimmed, a footer bar.
4. **Main window**: a greeting above the search bar, the shortcuts as
   keys under it, 32 px icon buttons, a status line (listening or not,
   the dictionary's age). The **+** menu keeps the APIs.
5. **Wording**: alerts, status texts and tooltips in the voice above.
6. Later: the settings, history and stash windows' own details, and new
   screenshots for the README.
7. **Title bar** (`src/ui/framed_window.{h,cpp}`), Windows only: every
   window has the app's own bar instead of the system's, in the window's
   colour all the way across (over a sidebar too), with the title in the
   middle, a minimize and a close button that goes brick red, and a
   thin, faint line along its bottom. No maximize: every window is
   fixed-size. FLTK makes the window borderless, so its sizes leave the
   system's frame out; when the HWND is made, before its first message,
   it gets a caption, the window menu and minimizing back, but its
   non-client area is made empty and the bar answers to Windows as the
   caption. Dragging, snapping, Alt+Space, the taskbar button, Alt+Tab
   and the shadow so all stay. A window shown anew is placed in the
   middle of the screen the mouse is on, as Windows would put a
   borderless one in the corner. On Linux the desktop's title bar stays:
   Wayland lets a window without one be dragged only through calls FLTK
   1.4 doesn't give the app.

The font files are in `resources/fonts/`, with their licence. On
Windows they're built into the `.exe` and loaded from memory
(`AddFontMemResourceEx`), so the program is still one file; on Linux
they're installed next to the dictionary and added to fontconfig.

## Settings to add

To `src/core/settings.h`, as new categories in the settings window:

- **Buffer**: length in seconds (with limits, e.g. 10–120), on/off, the
  hotkey, the default selection length, dictation mode on/off.
- **Anki**: deck, note type, field mapping, the last crop rectangle.

Done, except dictation mode (not built).

## Privacy

The app records everything the computer plays, all the time, so this has
to be clear and safe, and it's a point worth making in the pitch:

- Audio stays in memory and is never written to disk, except a clip the
  user adds to a card, and a line they stash for later (phase 9), which
  stays on disk until a card is made from it or they delete it.
- A visible sign that it's listening (tray icon), and a way to pause it.
  (Pausing is the on/off setting. The tray icon is still to do, with the
  rest of running in the background.)
- Nothing is sent anywhere except what the user chooses to look up.

## Open questions

Decided while building the Linux side, all as suggested:

- **Sample rate of the buffer**: 48 kHz mono, resampled to 16 kHz for
  whisper (src/core/resample.h).
- **Where cropping happens**: the card window, with the last crop
  already applied.
- **Which monitor**: the one with the focused window.
- **One window or two**: one capture window for the waveform, transcript
  and lookup; the card is a second window, since it's optional. Reading
  the screen joined it later as a second half (phase 8).
- **Hotkey while the window is open**: a new capture, replacing the one
  shown, since it's most likely a new line.

Still open:

- **Whisper model**: which size is fast enough on a typical student
  laptop for a 5–10 s clip? Measured on the 8-core laptop it was built
  on: about 6 s with base and 7 s with small for an 8 s clip, with the
  model already loaded. Whisper pads every clip to 30 s, so a short clip
  cost about as much as a long one. The encoder now looks at the clip
  plus 5 s, at least 10 s (`audio_context` in src/core/transcriber.cpp):
  large-v3-turbo-q5_0, which picks kanji far better than small, went from
  31-35 s to 10-13 s for a 4 s line, and from 32 s to 17-20 s for a 10 s
  one, with the same text. A window cut closer to the clip breaks the
  output.

  **Checked on real anime lines** (docs/transcription-tests.md): 50 from
  a loud comedy, 49 from a calmer drama, 48 from an action movie. On an
  i3-12100F, with the app's window:
  - large-v3-turbo-q5_0 gets 8% of the sounds wrong on the comedy and
    3.5% on the drama, in 4.4 s a line
  - small gets 8.8% and 6.2% wrong, in 1 s: it misses the drama's harder
    words (拒む, 観念, 家賃), the ones a learner looks up
  - tiny and base are much worse
  - the shorter window costs 0–3 points against the full 30 s, except
    under loud music and effects: there the default model gets 31.7% of
    the sounds wrong, and 23.2% with the full window (3 s on a GTX
    1050 Ti). Worth a "try again" with the full window, or using it
    whenever there's a GPU

  So large-v3-turbo-q5_0 stays the default, with small for slow
  computers. The tests also found that whisper.cpp's flash
  attention breaks the shorter window, so it's off now (see
  `Transcriber::load`). Not yet checked on a weak laptop, or on games,
  streams and YouTube.
