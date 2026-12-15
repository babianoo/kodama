<p align="center">
  <img src="resources/logo/logo.svg" width="160" alt="Kodama's logo: a little blue face with leaves for hair">
</p>

<h1 align="center">Kodama</h1>

<p align="center">Turn words you hear into flashcards.</p>

![A line from a video is captured with Win+Alt+C, selected on the waveform, transcribed, looked up in the dictionary and added to Anki, where the new card is shown](docs/capture.gif)

**Built with heavy AI assistance.**

A desktop app for learning Japanese from what you watch. It keeps the last
few seconds of whatever your computer is playing (anime in mpv, a YouTube
video, a stream). When you miss a line, press a shortcut and you can:

1. see the audio as a waveform and select the line, then play it back to
   check it,
2. transcribe the selection with [whisper.cpp](https://github.com/ggml-org/whisper.cpp),
   which runs on your own machine,
3. select any word in the transcript to look it up in the dictionary that
   comes with the app, inflected or not (悩んでた finds 悩む),
4. add it to Anki as a card with the sentence, the audio clip and a
   cropped screenshot of the moment, picked from the ones taken every
   few seconds while the line played.

The fast path is **shortcut → Enter → read**. Everything else is optional.

If you'd rather not stop the show, a third shortcut **stashes** the line
instead: it's saved without opening anything, with a short chime, and the
stash button in the main window opens it after the episode, exactly as a
capture would have. It can also be transcribed straight away, so the
stash shows what each line says.

For games and visual novels, a second shortcut reads the text on the
screen instead (OCR, with [PaddleOCR](https://github.com/PaddlePaddle/PaddleOCR)'s
models, also on your own machine). It opens the same window on its
**Screen** side; **Audio** is a click (or F2) away, so a visual novel's
line can be read off the screen and its voice put on the same card.

The main window is also a lookup tool: type or paste text, or record it
from the microphone (Record Input in the **+** menu), and search Jisho, DeepL or MyMemory. Successful
searches are kept in a history window.

It's written in C++23 with [FLTK](https://www.fltk.org/), and runs on
Windows and Linux. [PLAN.md](PLAN.md) has the design, what's done, and
what's still to try.

## Building

### Dependencies

Installed on the system:

- CMake 3.21 or newer, and a C++23 compiler (GCC or MinGW)
- FLTK (1.4 recommended)
- libcurl
- nlohmann_json 3.11 or newer
- libjpeg-turbo
- zlib, to read the dictionary's zip and pack the app's own dictionary file
- pkg-config
- On Linux: libpng, for screenshots from the desktop's screenshot portal
- Optional, on Linux: `wayland-client`, for a clipboard that works under
  Wayland
- Optional, on Linux: fontconfig, to use the app's own font (IBM Plex
  Sans JP, in `resources/fonts/`). The build puts it in `fonts/` next to
  the program. Without fontconfig, the app uses FLTK's fonts
- Optional, on Linux: libsystemd (its sd-bus), for screenshots on KDE,
  GNOME and X11. Without it, screenshots only work with grim
- Optional: Vulkan, to run whisper on the GPU (NVIDIA, AMD or Intel),
  about 5 times faster. Building it takes the Vulkan headers and loader,
  `glslc` and SPIRV-Headers (Arch: `vulkan-headers`, `vulkan-icd-loader`,
  `shaderc`, `spirv-headers`). It's used when they're all found; pass
  `-DKODAMA_GPU=OFF` to build for the CPU only, or `ON` to fail without
  them. The app then needs the Vulkan loader to start, which GPU drivers
  install. With no GPU, or not enough free video memory for the model,
  it transcribes on the CPU
- Optional: [onnxruntime](https://onnxruntime.ai/), to read text on the
  screen (Arch: `onnxruntime-cpu`; elsewhere Microsoft's prebuilt package,
  passed to CMake as `-DONNXRUNTIME_ROOT=<its folder>`). Without it, the
  screen capture says it can't read. On Windows, use Microsoft's package
  rather than MSYS2's: it's one self-contained DLL, which the build copies
  next to the `.exe` (Windows has an old `onnxruntime.dll` of its own in
  System32 that would load instead)

Built with the app, as git submodules in `external/`:

- [whisper.cpp](https://github.com/ggml-org/whisper.cpp), for speech to text
- [miniaudio](https://github.com/mackron/miniaudio), for recording and playback

Fetch the submodules first:

```bash
git submodule update --init
```

### Linux

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
```

```bash
cmake --build build -j
```

### Windows (MinGW + vcpkg)

Install curl, nlohmann-json and libjpeg-turbo with vcpkg's
`x64-mingw-static` triplet, and point `CMAKE_PREFIX_PATH` at an FLTK
build. `-static` links everything into one `.exe`:

```bash
cmake -B build -G "MinGW Makefiles" -DCMAKE_TOOLCHAIN_FILE=C:/vcpkg/scripts/buildsystems/vcpkg.cmake -DVCPKG_TARGET_TRIPLET=x64-mingw-static -DVCPKG_HOST_TRIPLET=x64-mingw-static -DCMAKE_PREFIX_PATH=C:/deps/fltk -DCMAKE_EXE_LINKER_FLAGS=-static
```

```bash
cmake --build build -j
```

That build is tuned for your own CPU. To make an `.exe` you can send to
other people, turn off `GGML_NATIVE` and target the AVX2 instruction set
instead. Any x64 PC from about 2013 or later supports it. `-s` strips the
debug symbols:

```bash
cmake -B build-dist -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE=C:/vcpkg/scripts/buildsystems/vcpkg.cmake -DVCPKG_TARGET_TRIPLET=x64-mingw-static -DVCPKG_HOST_TRIPLET=x64-mingw-static -DCMAKE_PREFIX_PATH=C:/deps/fltk "-DCMAKE_EXE_LINKER_FLAGS=-static -s" -DGGML_NATIVE=OFF -DGGML_AVX=ON -DGGML_AVX2=ON -DGGML_FMA=ON -DGGML_F16C=ON -DGGML_BMI2=ON
```

```bash
cmake --build build-dist -j --target kodama
```

`build-dist/kodama.exe` then runs on its own. It only uses DLLs that
come with Windows 10 and 11.

### Windows (MSYS2), an `.exe` to hand out

With MSYS2's UCRT64 packages instead of vcpkg, `-DKODAMA_STATIC=ON`
links its static libraries into the `.exe` instead of copying their DLLs
next to it:

```bash
cmake -B build-dist -G Ninja -DCMAKE_BUILD_TYPE=Release -DKODAMA_STATIC=ON -DCMAKE_EXE_LINKER_FLAGS=-s -DONNXRUNTIME_ROOT=<onnxruntime folder> -DGGML_NATIVE=OFF -DGGML_AVX=ON -DGGML_AVX2=ON -DGGML_FMA=ON -DGGML_F16C=ON -DGGML_BMI2=ON
```

```bash
cmake --build build-dist -j --target kodama dictionary
```

Hand out `kodama.exe`, `onnxruntime.dll` and `jitendex.kdict` from
`build-dist` together in one folder, with Kodama's `LICENSE.txt` and
`THIRD-PARTY-NOTICES.txt` (the build copies both next to the `.exe`),
onnxruntime's `LICENSE` and `ThirdPartyNotices.txt`, and the font's
licence, `IBMPlexSansJP-OFL.txt` (the font itself is built into the
`.exe`). The `.exe` also needs `vulkan-1.dll`, which GPU
drivers install; build with `-DKODAMA_GPU=OFF` for PCs without one, or
hand out the installer below, which brings its own.

### The Windows installer

`installer/make_installer.ps1` makes `Kodama-Setup-<version>.exe` in
`build-dist` from the build above, with [Inno Setup](https://jrsoftware.org/isinfo.php)
(`scoop install extras/inno-setup`):

```powershell
powershell -ExecutionPolicy Bypass -File installer\make_installer.ps1
```

It installs for the current user, without admin rights, into
`%LOCALAPPDATA%\Programs\Kodama`, with a Start menu shortcut, an entry in
Windows' installed apps to uninstall it, and a choice to start Kodama at
sign-in. Next to the `.exe` go the dictionary, `onnxruntime.dll`, the
Visual C++ runtime that `onnxruntime.dll` needs (copied from System32:
not every Windows has it), Kodama's `LICENSE.txt` and
`THIRD-PARTY-NOTICES.txt`, and the other licences in `licenses`. For a GPU build it also
installs the Vulkan loader the build linked against, but only where
Windows has no `vulkan-1.dll` (no GPU driver); the app then transcribes
on the CPU. The script stops if anything it installs imports a DLL that
is neither installed with it nor part of Windows.

Installing again over a running Kodama, or uninstalling it, quits it
first. Uninstalling keeps your settings, history and models (see
[Where files go](#where-files-go)) unless you say to delete them.

### The Linux AppImage

`installer/make_appimage.sh` makes `Kodama-<version>-x86_64.AppImage`,
one file that runs on most distributions: make it executable and run it.
GitHub Actions makes it for each release and attaches it beside the
Windows installer (`.github/workflows/appimage.yml`, which also lists the
packages it needs on Ubuntu). It's built on Ubuntu 24.04, so it runs on
systems with glibc 2.39 or newer: Ubuntu 24.04, Fedora 40, Debian 13, Arch
and later.

```bash
ONNXRUNTIME_ROOT=<onnxruntime-linux-x64 folder> installer/make_appimage.sh
```

It's `cmake --install` into an AppDir (the program in `bin`, the
dictionary and fonts in `share/kodama`, a `.desktop` file and the icon),
packed with [linuxdeploy](https://github.com/linuxdeploy/linuxdeploy) and
the libraries the app needs, onnxruntime's among them. The system's Vulkan
loader is used, so the GPU drivers have to bring it (`libvulkan1`,
`vulkan-icd-loader`). From an AppImage:

- Settings > Shortcuts gives the AppImage's own path in the commands to
  bind, so keep it where it is, or bind them again after moving it.
- On KDE, screenshots go through the portal: KWin only lets programs it
  finds a `.desktop` file for take them itself.

### The dictionary

Configuring also fetches the latest [Jitendex](https://jitendex.org) zip
(about 40 MB) into the build folder, and the build converts it to
`jitendex.kdict` next to the program, which takes about half a minute.
That file is the dictionary the app ships with: **hand it out together
with the program**, in the same folder. It's the one part of a build
that isn't Kodama's code, and it's under its own licence (see
[Sources](#sources)).

- The zip is fetched again once the copy in the build folder is a week
  old, so a build to hand out has a current dictionary.
- `-DKODAMA_DICTIONARY_ZIP=<zip>` converts a zip you already have
  instead, e.g. where the build has no network.
- `-DKODAMA_DICTIONARY=OFF` builds none. The app then looks words up
  on jisho.org until it has downloaded the dictionary itself.
- On Windows, the vcpkg triplet needs `zlib` too, and a build with
  `--target kodama` needs `--target dictionary` as well.

### Tests

The parts that don't need an audio device or a window have plain test
executables:

```bash
ctest --test-dir build
```

## Setting it up

Everything is in **Settings**:

- **General**: your DeepL key (free or Pro). It can also come from the
  `DEEPL_API_KEY` environment variable, which is never saved. With a key,
  transcripts and screen text are translated as soon as they're there;
  untick **Translate automatically** to only translate with the Translate
  button (Ctrl+T), e.g. to save the key's quota. Also how many searches the
  history keeps, clearing it, and the mouse wheel's scroll speed.
- **Speech-to-Text**: download a whisper model and choose it. `small` is a
  good start; `large-v3-turbo-q5_0` picks kanji much better but is slower.
  Downloads are checked against their SHA-1. It runs on the GPU unless you
  untick **Transcribe on the GPU**, e.g. to leave a game all the video
  memory. You can also choose the microphone here.
- **Recording**: turn the rolling buffer on or off, set how many seconds it
  keeps (and how much of the end is selected when a capture opens), and
  what stashing a line does.
- **Shortcuts**: the capture, screen capture and stash shortcuts, from
  the keyboard and (on Windows) a game controller.
- **Anki**: choose the deck and note type, and which field gets the word,
  reading, meaning, sentence, audio and picture. The note type is
  Kodama's own unless you pick another: the sentence on the front, the
  word, meaning, audio and picture on the back, in large Japanese type. It's
  added to Anki with your first card. With another note type, fields are
  guessed from their names. Needs Anki running with the
  [AnkiConnect](https://ankiweb.net/shared/info/2055492159) add-on.
  Cards can also get the **word's audio**, the word said on its own,
  like Yomitan's. Kodama comes with none: it's fetched as the card window
  opens, from a URL of your own with `{term}` and `{reading}` in it (e.g.
  a Yomitan local audio server's), and from JapanesePod101 if you tick it.
  Both are off until you set them. The card window then has a button to
  hear it beside the reading, and a box to leave it off.

Hover over a setting for more on what it does.

### The capture shortcuts

There are two: the capture, which opens what the computer played and
what's on the screen, and the stash, which saves a capture for later.
The capture opens on the side you last switched to: Audio to transcribe
the line, Screen to read the text on the screen.

- **Windows**: `Win+Alt+C` and `Win+Alt+Z` by default. Change them in
  Settings > Shortcuts by pressing the new keys in their box.
- **Linux**: Wayland doesn't let apps grab keys, so bind keys in your
  desktop to `kodama --capture` and `kodama --stash`, which tell the
  running app what to do. Settings > Shortcuts shows the commands with
  the right path. For Hyprland:

  ```
  bind = SUPER, A, exec, /path/to/kodama --capture
  bind = SUPER, Z, exec, /path/to/kodama --stash
  ```

  On KDE, add each command in System Settings > Shortcuts > Add New >
  Command or Script.
- **Controller** (Windows only for now): each can also be buttons held
  together on a game controller, e.g. `Back+A`. None are set at first,
  since no buttons are free in every game. Set them under Controller in
  Settings > Shortcuts: click a box, press the buttons together and let
  go; Delete clears it. The game still gets the buttons too. Xbox
  controllers work, and others that act like one (XInput), e.g. a
  PlayStation one through DS4Windows.

### Screenshots on Linux

On wlroots desktops such as Hyprland or Sway, screenshots use
[grim](https://sr.ht/~emersion/grim/) if it's installed. On KDE,
Kodama asks KWin itself for the monitor with the focus, which takes a
few hundredths of a second. KWin decides which programs may: if it says
no, Kodama prints so once, and adding
`X-KDE-DBUS-Restricted-Interfaces=org.kde.KWin.ScreenShot2` to the
`.desktop` file that starts Kodama lets it.

Elsewhere (GNOME, X11, or a KWin that says no) screenshots go through
the desktop's screenshot portal (xdg-desktop-portal), which:

- may ask once whether Kodama can take screenshots,
- takes all your monitors, not just the one with the video, so crop to
  it as usual (on KDE it's cut down to the monitor with the focus, with
  `kscreen-doctor`),
- is slower: about 2 s on KDE before the capture window opens,
- is too slow to ask every few seconds, so there the card only has the
  screenshot taken when you pressed the shortcut.

## Using a capture

1. Press the shortcut. The window opens with the end of the buffer
   selected.
2. Drag on the waveform to change the selection. **Space** plays and
   stops it.
3. **Enter** transcribes the selection. **Esc** cancels a transcription
   that's running. Words whisper wasn't sure it heard right (under 50%
   likely) are highlighted in pale gold: listen for those before trusting
   them.
4. Select text in the transcript to look it up. The card gets the first
   entry found; to use another, click the circle before it. The picked
   entry's circle has a brown dot, and the entry is tinted.
5. To make a card, press **Add to Anki**, check the fields, crop the
   screenshot to the video (the last crop is remembered), and press
   **Add card**. The card gets the selected audio unless you untick
   **On the card**; the play button beside it plays it, as does Space
   when you aren't typing in a field. Cards are tagged
   `kodama`.

   While it records, Kodama also keeps a screenshot every 3 seconds,
   so you don't have to press the shortcut at the right moment. The card
   starts with the one taken nearest the middle of your selection, and a
   row of the others under it, each with how long before the shortcut it
   was taken: click one to use it instead. Settings > Recording turns
   this off or changes how many seconds apart they are.

### With subtitles

If you have the subtitles of what you're watching (an `.srt` or `.ass`
file, in Japanese), press **Subtitles...** to import them. They're shown
under the waveform and kept for the next captures until you press
**Remove**; without them, the window stays as it was.

- Each transcript is looked for in them. When a line is close enough
  (a different kanji, kana or punctuation is fine), that line is shown in
  its place, since the subtitles have it right. **Use Whisper's** goes back
  to what whisper heard.
- That also syncs the subtitles to the audio. Fine-tune it by dragging
  them or turning the mouse wheel over them; the time beside them is where
  the video was when you captured. It carries over to the next captures by
  the clock, so pausing the video throws it off until the next line is
  found.
- Click a line on the subtitles to use it as the text.

## Using the stash

1. While watching, press the stash shortcut. Nothing opens; a rising
   chime says the line was kept, a low one that it wasn't (e.g. with the
   buffer off; the stash window then says why). The whole buffer is kept,
   with a screenshot.
2. Afterwards, press the stash button (the tray, left of History) in the
   main window. It shows how many lines are waiting, and lists them newest
   first, with their screenshot, when, and how long.
3. Double-click one, or press **Enter**, to open it in the capture
   window, then go on as with a capture. Adding a card from it takes it
   out of the stash. **Delete** removes one, **Clear All** all of them.

With **Transcribe stashed lines right away** in Settings > Recording,
each line's selection is transcribed in the background as soon as it's
stashed: the stash shows what it says, and opening it shows the
transcript without pressing Enter. It's off by default, since whisper then
runs while you watch, which can slow down a game.

## Using a screen capture

The capture window has two sides, switched with the buttons at its top
or **F2**: **Audio**, the waveform above, and **Screen**, the
screenshots. Each has its own text and lookups, and a brown dot on the
other side says it has text too. The capture shortcut takes the audio
in the buffer and the screenshots kept while it played, and opens on the
side you last switched to, so after switching to Screen once, the next
captures open there until you switch back. With the buffer off it opens
on Screen.

1. Press the capture shortcut in the game, and switch to Screen if it
   opens on Audio. Screen shows the screenshot taken then, and the text
   on it is read. The first time, the models that read it are downloaded
   (about 30 MB). After that, a capture opened on Audio reads the screen
   in the background too, so it's there when you switch.
2. Drag around the text box in the screenshot to read only that. It's
   kept for the game, so the next capture there reads only it too.
   **Whole screen** goes back to all of it.
3. If the line you wanted is already gone, click an earlier screenshot in
   the row under it (taken every 3 seconds, as for cards) to read that
   one instead.
4. Select text to look it up, and **Add to Anki** as with a capture. The
   card gets the screenshot the text was read from, and the audio
   selected on the Audio side, e.g. a visual novel's voice line: switch
   to Audio to select it and hear it first. Untick it on the card for a
   game without voices; the next card from the screen starts the same.
   With the buffer off there's no audio, and only the screenshot taken
   when you pressed the shortcut.

![The capture window: the selected line's waveform, its transcript with 張り切り selected, and its dictionary entry, 張り切る](docs/lookup.png)

![Add to Anki: the word, reading, meaning and sentence filled in, the line's audio, and the screenshot to crop, picked from the frames around it](docs/card.png)

## Where files go

| What | Windows | Linux |
| --- | --- | --- |
| The program, installed | `%LOCALAPPDATA%\Programs\Kodama` | |
| `settings.json` | `%APPDATA%\Kodama` | `$XDG_CONFIG_HOME/Kodama` (`~/.config/Kodama`) |
| `history.json` | `%APPDATA%\Kodama` | `$XDG_STATE_HOME/Kodama` (`~/.local/state/Kodama`) |
| Stashed lines | `%APPDATA%\Kodama\stash` | `$XDG_STATE_HOME/Kodama/stash` (`~/.local/state/Kodama/stash`) |
| Whisper models | `%LOCALAPPDATA%\Kodama\models` | `$XDG_DATA_HOME/Kodama/models` (`~/.local/share/Kodama/models`) |
| Screen reading models | the same, in `ocr` | the same, in `ocr` |
| The dictionary it shipped with | `jitendex.kdict`, next to `kodama.exe` | next to `kodama`, or in `../share/kodama` from it |
| A dictionary it updated to | `%LOCALAPPDATA%\Kodama\dictionary` | `$XDG_DATA_HOME/Kodama/dictionary` |
| The frequency list, once downloaded | `frequencies.kfreq`, in the same folder | the same |

An unreadable `settings.json` is renamed to `settings.json.bad` rather
than overwritten.

## Privacy

The app listens to everything your computer plays, so:

- The buffer, and the screenshots kept every few seconds, stay in memory
  and are never written to disk, except a clip you add to a card, and
  lines you stash. A stashed line (its audio and screenshots, about 3 MB
  for 30 seconds, and as much again for the screenshots) stays on disk
  until you make a card from it or delete it, and only your user can read
  it.
- Transcription and reading the screen run locally. Nothing is sent anywhere except what you
  choose to look up (to DeepL or MyMemory, or to Jisho when the
  dictionary on your computer has nothing for it) and cards you add to
  your own Anki. Words found in that dictionary are looked up without
  sending anything.
- When the dictionary is over 30 days old, the app asks jitendex.org
  whether there's a newer one, which sends nothing but the request.
- The one exception: with a DeepL key, each transcript and each text read
  on the screen is sent to DeepL to translate, without asking. Settings >
  General turns that off.
- Turning the buffer off in Settings > Recording stops it recording.

## Known gaps

- On GNOME, and on KDE when KWin doesn't let Kodama take screenshots
  itself, the screenshot portal makes the capture window take about 2 s
  to open.
- On Windows, screenshots use GDI; some hardware-accelerated video may
  come out black. DRM-protected video (Netflix and the like) always does.
- No tray icon or start-with-Windows yet.
- Pictures in dictionary entries (a few hundred words have one) aren't
  shown or put on cards.
- Cards have no pitch accent: the dictionary has none.
- Word audio comes only from where you point it (Settings > Anki). The
  card window can play MP3, WAV and FLAC; other kinds still go on the card.

See [PLAN.md](PLAN.md) for the rest.

## Sources

Kodama looks words up in **Jitendex**, and its cards carry Jitendex's
entries. The same credits are in the app, under Settings > Sources, with
the dictionary's age and a button to get the latest one.

- [Jitendex](https://jitendex.org), © Stephen Kraus, is used under the
  [Creative Commons Attribution-ShareAlike 4.0 licence](https://creativecommons.org/licenses/by-sa/4.0/).
  Kodama converts it into one file, `jitendex.kdict`, rearranged so a
  word is found quickly; its text isn't changed. That file is under the
  same licence, isn't encrypted, and its layout is described in
  [src/core/dictionary.h](src/core/dictionary.h) and
  [dictionary.cpp](src/core/dictionary.cpp), so you may copy, read and
  share it on the same terms.
- Jitendex is built from the [JMdict](https://www.edrdg.org/wiki/index.php/JMdict-EDICT_Dictionary_Project)
  dictionary files. These files are the property of the
  [Electronic Dictionary Research and Development Group](https://www.edrdg.org/),
  and are used in conformance with the Group's
  [licence](https://www.edrdg.org/edrdg/licence.html).
- Its example sentences are from [Tatoeba](https://tatoeba.org), under
  [CC BY 2.0 FR](https://creativecommons.org/licenses/by/2.0/fr/). On a
  card, each sentence links to its page on Tatoeba, which names who
  wrote it.
- Which reading goes over which kanji is from
  [JmdictFurigana](https://github.com/Doublevil/JmdictFurigana), under
  CC BY-SA 4.0.

The JMdict licence asks that software using the data keeps it up to
date. A build ships with the Jitendex that was current when it was made,
and the app looks for a newer one whenever the one it has is over 30
days old, offering to download it. Settings > Sources does the same on
demand.

Without the dictionary file, or for a search it has nothing for (in
English, say), words are looked up on [jisho.org](https://jisho.org)
instead.

Only if you turn it on in Settings > Anki, a card's word audio is
fetched from [JapanesePod101](https://www.japanesepod101.com), the way
Yomitan fetches it. The recordings are Innovative Language Learning's;
Kodama comes with none of them and has no agreement with them.

### The font

The app's text is set in [IBM Plex Sans JP](https://github.com/IBM/plex),
© IBM Corp., under the [SIL Open Font License 1.1](https://openfontlicense.org)
(`resources/fonts/OFL.txt`, which the build copies next to the program as
`IBMPlexSansJP-OFL.txt`). The font files are the ones published in
[Google Fonts' repository](https://github.com/google/fonts/tree/main/ofl/ibmplexsansjp).

### Word frequency

Settings > Sources can also download **JPDBv2㋕**, a frequency list in
Yomitan's format from
[Kuuuube's yomitan-dictionaries](https://github.com/Kuuuube/yomitan-dictionaries),
built from [jpdb.io](https://jpdb.io)'s frequency list by jpdb, Kuuube
and Gecko. Each word is then shown with it the way Yomitan shows it, e.g.
`JPDBv2㋕ 312, 19896㋕` for 読む: its rank among the words in jpdb.io's
corpus (lower is more common) and, marked ㋕, its rank when it's written
in kana. Its licence isn't stated, so it isn't shipped with Kodama:
the app downloads it (about 6 MB, checked against its SHA-1) only when
you press Download, and converts it to `frequencies.kfreq`, whose layout
is described in [src/core/frequency_list.h](src/core/frequency_list.h).

## License

Copyright (C) 2026 Emir Saba Arslan

Kodama is free software: you can redistribute it and/or modify it under
the terms of the [GNU General Public License](LICENSE) as published by
the Free Software Foundation, either version 3 of the License, or (at
your option) any later version. It comes with no warranty.

What it's built with and ships that isn't its own (whisper.cpp,
onnxruntime, the font, the dictionary and the rest) keeps its own
licence: [THIRD-PARTY-NOTICES.txt](THIRD-PARTY-NOTICES.txt) lists each,
with the notices it asks for. The dictionary, `jitendex.kdict`, is data
under CC BY-SA 4.0, not under the GPL (see [Sources](#sources)).
