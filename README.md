<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="resources/logo/kit/svg/kodama-logo-night.svg">
    <img src="resources/logo/kit/svg/kodama-logo.svg" width="160" alt="Kodama's logo: a little denim acorn with its cognac cap pulled down, sneaking a look at the beauty mark on its cheek">
  </picture>
</p>

<h1 align="center">Kodama</h1>

<p align="center">Turn words you hear into flashcards.</p>

![A line from a video is captured with Win+Alt+C, selected on the waveform, transcribed, looked up in the dictionary and added to Anki, where the new card is shown](docs/capture.gif)

## Built with heavy AI assistance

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

Spanish can be learnt the same way, as an experimental feature: see
[Other languages](#other-languages).

It's written in C++23 with [FLTK](https://www.fltk.org/), and runs on
Windows and Linux.

## Installing

Each release on the [Releases page](https://github.com/babianoo/kodama/releases)
has a Windows installer and a Linux AppImage. To build it yourself instead,
see [Building](#building).

There's no macOS version, and none planned for now: recording what the
computer plays, the global shortcuts and the screenshots are written
for Windows and Linux only.

> [!IMPORTANT]
> Keep your graphics drivers up to date. Kodama uses your graphics card
> (through Vulkan) to turn speech into text, and old drivers can make it
> close as soon as it looks for the card, e.g. when you open Settings.
> On Windows, get the latest driver from
> [NVIDIA](https://www.nvidia.com/en-us/drivers/),
> [AMD](https://www.amd.com/en/support/download/drivers.html) or
> [Intel](https://www.intel.com/content/www/us/en/support/detect.html);
> Windows Update's are often older. On Linux, update your system: Mesa
> brings the drivers for AMD and Intel.

### Windows

Windows 10 or 11, 64-bit.

1. Download `Kodama-Setup-<version>.exe` from the latest release.
2. Run it. Windows may say "Windows protected your PC", since the
   installer isn't signed (it takes many $ to sign the app):
   click **More info**, then **Run anyway**. It
   installs for your user only, so it doesn't ask for admin rights.
4. Choose what you'd like on the way. Both are off unless you tick them:
   - **Start Kodama when I sign in**, so the shortcuts work without
     starting it first. Recommended if you use it most days.
   - **Make a desktop shortcut**. There's always one in the Start menu.
5. Leave **Start Kodama now** ticked and press **Finish**. Then go on with
   [Setting it up](#setting-it-up).

It goes into `%LOCALAPPDATA%\Programs\Kodama`. Kodama says in its main
window when a new version is out, with a link to it. To update, run a newer
installer: it installs over the old version, quitting Kodama first if
it's running, and keeps your settings. To change whether it starts at
sign-in, run the installer again and tick or untick it.

### Linux

It runs on Ubuntu 22.04, Fedora 36, Debian 12, Arch and newer (glibc 2.35
or newer), and needs:

- PipeWire or PulseAudio, to record what the computer plays
- the Vulkan loader (`libvulkan1`, or `vulkan-icd-loader` on Arch), which
  GPU drivers usually bring
- FUSE, for the AppImage to mount itself. Without it, run it with
  `--appimage-extract-and-run`
- optional: [grim](https://sr.ht/~emersion/grim/) on Hyprland, Sway and
  other wlroots desktops, for the screenshots kept every few seconds
  (see [Screenshots on Linux](#screenshots-on-linux))

1. Download `Kodama-<version>-x86_64.AppImage` from the latest release.
2. Move it somewhere it can stay, and give it a name without the version,
   e.g. `~/Applications/Kodama.AppImage`. The shortcuts you bind point at
   this path, so they keep working when you replace the file with a newer
   one under the same name.
3. Make it executable and run it:

   ```bash
   chmod +x ~/Applications/Kodama.AppImage
   ```

   ```bash
   ~/Applications/Kodama.AppImage
   ```

4. Bind the capture shortcuts in your desktop (see
   [The capture shortcuts](#the-capture-shortcuts)), then go on with
   [Setting it up](#setting-it-up).

Optional, right after:

- **A menu entry.** The AppImage doesn't add one itself. Make
  `~/.local/share/applications/kodama.desktop` with the AppImage's full
  path (`~` doesn't work here):

  ```ini
  [Desktop Entry]
  Type=Application
  Name=Kodama
  Comment=Turn words you hear into flashcards
  Exec=/home/you/Applications/Kodama.AppImage
  Categories=Education;
  ```

  [Gear Lever](https://github.com/mijorus/gearlever) or AppImageLauncher
  can do this for you instead.
- **Start it when you sign in**, so the shortcuts always work: copy that
  file into `~/.config/autostart/`, or on Hyprland add
  `exec-once = ~/Applications/Kodama.AppImage` to `hyprland.conf`.

### Betas

Now and then there's a beta, e.g. `0.6.0-beta.1`, to try what isn't
finished yet. They're marked **Pre-release** on the
[releases page](https://github.com/babianoo/kodama/releases), and Kodama
only mentions them if you're already running one: it then tells you about
newer betas, and about the finished version once it's out. A beta installs
over your current version and uses the same settings, history and stash.

You can go back from a beta by installing the finished version over it. It
reads the beta's settings, history and stash, but it doesn't know what's
new in them, so once it saves them again, that's gone: after going back
from one with [other languages](#other-languages) to 0.5.6, their deck and
note type have to be chosen again, and the searches made in them count as
Japanese. Your Japanese settings and your stashed lines aren't affected.

## Uninstalling

- **Windows**: Settings > Apps > Installed apps > Kodama > Uninstall. It
  quits Kodama if it's running, then asks whether to delete your
  settings, history, stashed lines and downloaded models too; say no to
  keep them for a later install.
- **Linux**: delete the AppImage, any `.desktop` files you made for it,
  and the keys you bound. Your settings, history, stash and models stay
  in the folders under [Where files go](#where-files-go): delete
  `~/.config/Kodama`, `~/.local/state/Kodama` and `~/.local/share/Kodama`
  to remove them too.

Cards you added stay in Anki either way, with the Kodama note type.

## Setting it up

Kodama works without any setup for looking words up. For captures and
cards, do these once, right after installing:

1. **Download a whisper model**, in Settings > Speech-to-Text: press
   **Download** beside the one marked **Recommended**. With a graphics card
   that's `large-v3-turbo-q5_0` (547 MiB), for the balance of speed and
   incredible accuracy, and without one it's `small` (466 MiB). See
   [Which whisper model](#which-whisper-model) for when to take another.
3. **Connect Anki**: install the [AnkiConnect](https://ankiweb.net/shared/info/2055492159)
   add-on in Anki (Tools > Add-ons > Get Add-ons, code `2055492159`), and
   restart Anki. With Anki open, choose a deck in Settings > Anki.
4. **Set the capture shortcuts**. On Windows they're `Win+Alt+C` and
   `Win+Alt+Z` from the start; on Linux, bind them in your desktop (see
   [The capture shortcuts](#the-capture-shortcuts)).
5. Optional, any time:
   - a DeepL API key in Settings > General, to translate whole lines
     better than MyMemory does without one (a free key works; see
     [Translating lines](#translating-lines)),
   - the frequency list in Settings > Sources (see
     [Using it well](#using-it-well)),
   - word audio in Settings > Anki (the same),
   - on Windows, buttons on a game controller for the shortcuts.

Then play something, and leave Kodama running in the background: the
shortcuts only work while it runs, and closing the main window quits it,
so minimise it instead. The dot at the bottom left of the main window is
red while it's listening.

Everything is in **Settings**:

- **General**: the language you're learning (see
  [Other languages](#other-languages)). Who translates your lines,
  MyMemory or DeepL, and whether they do it as soon as a transcript or
  screen text is there (**Translate automatically**) or only with the
  Translate button (Ctrl+T); see [Translating lines](#translating-lines).
  Your DeepL key (free or Pro), which can also come from the
  `DEEPL_API_KEY` environment variable, which is never saved, and an email
  address for MyMemory. Also how many searches the
  history keeps, clearing it, and the mouse wheel's scroll speed for the parts
  of windows that can be scrolled (like the dictionary on the main page).
- **Speech-to-Text**: download a whisper model and choose it.
  The one marked **Recommended** depends on your computer:
  `large-v3-turbo-q5_0` with a graphics card of 3 GB or more, otherwise
  `small`, also when whisper is set not to use the GPU.
  Downloads are checked against their SHA-1. It runs on the GPU
  unless you untick **Transcribe on the GPU**, e.g. to leave a game all the
  video memory. You can also choose the microphone here.
  > For my 1050Ti on `large-v3-turbo-q5_0`, it took less time to transcribe
  > the line than it actually lasted. So, technically, you can transcribe the
  > entire media faster than you watch.
- **Recording**: turn the rolling buffer on or off, set how many seconds it
  keeps (30 at first; how much of the end is selected when a capture
  opens, 8 at first), how often a screenshot is kept, and what stashing a
  line does.
- **Shortcuts**: the capture and stash shortcuts, from the keyboard and
  (on Windows) a game controller. On Linux, the commands to bind.
- **Anki**: choose the deck and note type, and which field gets the word,
  reading, pitch accent, reading in compounds, meaning, sentence, audio and
  picture. The note type is Kodama's own unless you pick another: the
  sentence on the front, the word, its pitch accent, meaning, audio and
  picture on the back. It's
  added to Anki with your first card. With another note type, fields are
  guessed from their names. Needs Anki running with the
  [AnkiConnect](https://ankiweb.net/shared/info/2055492159) add-on.
  Cards can also get the **word's audio**, the word said on its own,
  like Yomitan's. Kodama comes with none: it's fetched as the card window
  opens, from a URL of your own with `{term}` and `{reading}` in it (e.g.
  a Yomitan local audio server's), and from JapanesePod101 if you tick it.
  Both are off until you set them. The card window then has a button to
  hear it beside the reading, and a box to leave it off.
- **Sources**: Kodama's version and whether to be told when a new one is
  out, the dictionary's age, with a button to get the latest one, the
  frequency list, and the credits.

Hover over a setting for more on what it does.

### The capture shortcuts

There are two: the capture, which opens what the computer played and
what's on the screen, and the stash, which saves a capture for later.
The capture opens on the side you last switched to: Audio to transcribe
the line, Screen to read the text on the screen.

- **Windows**: `Win+Alt+C` and `Win+Alt+Z` by default. Change them in
  Settings > Shortcuts by clicking a box and pressing the new keys. They
  work in any app, even fullscreen.
- **Linux**: Wayland doesn't let apps grab keys, so bind keys in your
  desktop to `kodama --capture` and `kodama --stash`, which tell the
  running app what to do. Settings > Shortcuts shows both commands with
  the right path, ready to copy: from the AppImage, that's the AppImage's
  own path, e.g. `/home/you/Applications/Kodama.AppImage --capture`.
  Kodama has to be running already: the command doesn't start it. Use
  the full path, since some desktops don't expand `~`.
  - **Hyprland** 0.55 or later, in `~/.config/hypr/hyprland.lua`:

    ```lua
    hl.bind("SUPER + ALT + C", hl.dsp.exec_cmd("/path/to/kodama --capture"))
    hl.bind("SUPER + ALT + Z", hl.dsp.exec_cmd("/path/to/kodama --stash"))
    ```

    Older versions, or if you still use `~/.config/hypr/hyprland.conf`:

    ```
    bind = SUPER ALT, C, exec, /path/to/kodama --capture
    bind = SUPER ALT, Z, exec, /path/to/kodama --stash
    ```

  - **Sway** or **i3**, in `~/.config/sway/config` or `~/.config/i3/config`:

    ```
    bindsym Mod4+Mod1+c exec /path/to/kodama --capture
    bindsym Mod4+Mod1+z exec /path/to/kodama --stash
    ```

  - **KDE Plasma**: System Settings > Shortcuts > Add New > Command or
    Script, once for each command, then set its key.
  - **GNOME**: Settings > Keyboard > View and Customize Shortcuts >
    Custom Shortcuts > Add Shortcut, once for each command.
  - **Xfce**: Settings > Keyboard > Application Shortcuts > Add.
  - Elsewhere: whatever your desktop calls custom shortcuts or "run a
    command" keys.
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
`.desktop` file that starts Kodama lets it. From an AppImage, it
always goes through the portal.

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

   What's been transcribed stays gold on the waveform, also in the next
   capture if it's still in the buffer. Click it to select it and get its
   text back without transcribing it again; **Enter** then does it again,
   e.g. with another model, and **Del** deletes its text and the gold, also
   from the stash if it's a stashed line. What you drag snaps to its edges:
   hold **Ctrl** to stop that. A line transcribed inside a longer one is a
   deeper gold, and clicking there gets that one.

   Select part of a gold section to get only what's said in that part,
   without transcribing it again, e.g. one line out of 30 seconds. A card
   then has that text with its audio. Cutting off a pause leaves the text as
   it is. Whisper's timing can be a syllable or so off: if a word is missing
   at an edge, drag that edge a little, or press **Enter** to transcribe the
   part on its own. A part is only translated when you press **Translate**.
   Lines stashed before this was added don't know when their words were
   said: transcribe them again to select parts of them.
4. Double-click a word in the transcript, or drag over it, to look it up.
   Japanese has no spaces, so the dictionary is used to find where the word
   starts and ends, with its ending: 悩んでた, not only 悩. When it gets that
   wrong, mostly in a row of kana, drag instead. The card gets the first
   entry found; to use another, click the circle before it. The picked
   entry's circle has a brown dot, and the entry is tinted.
5. To make a card, press **Add to Anki**, check the fields, crop the
   screenshot to the video (the last crop is remembered), and press
   **Add card**. Hold **Shift** while you drag to keep the crop's shape: a
   new one gets the screenshot's, and one you resize stays as it is.
   The card gets the selected audio unless you untick
   **On the card**; the play button beside it plays it, as does Space
   when you aren't typing in a field. Cards are tagged
   `kodama`.

   While it records, Kodama also keeps a screenshot every 3 seconds,
   so you don't have to press the shortcut at the right moment. The card
   starts with the one taken nearest the middle of your selection, and a
   row of the others under it, each with how long before the shortcut it
   was taken: click one to use it instead. Settings > Recording turns
   this off or changes how many seconds apart they are.

To keep the line for later instead, press **Stash** (top right, or
**Ctrl+S**), on either side. It goes in the [stash](#using-the-stash) as it
is, with what's transcribed and translated, and stays there when you make a
card from it unless you untick **Keep it stashed**, which takes the button's
place.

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
- Files in UTF-8, UTF-16, Shift-JIS and EUC-JP can be read, so older
  Japanese ones work too, and Windows-1252 while learning Spanish. For any other, Kodama asks you to save it as
  UTF-8.

## Using the stash

1. While watching, press the stash shortcut. Nothing opens; a rising
   chime says the line was kept, a low one that it wasn't (e.g. with the
   buffer off; the stash window then says why). The whole buffer is kept,
   with a screenshot.
   > You can turn off the chime through Settings > Recording > "Chime when
   > a line is stashed"
3. Afterwards, press the stash button (the tray, left of History) in the
   main window. It shows how many lines are waiting, and lists them newest
   first, with their screenshot, when, and how long.
3. Double-click one, or press **Enter**, to open it in the capture
   window, then go on as with a capture. Adding a card from it takes it
   out of the stash, unless **Keep it stashed** (top right of the capture
   window) is ticked. **Delete** removes one, **Clear All** all of them.

   What you transcribe or translate in it is saved with it, so it's there
   when you open it again, on the part you transcribed last. A line you
   stash after transcribing it in a capture has that already.
   > To keep every stashed line, tick Settings > General > "Keep every
   > stashed line"

> [!WARNING]
> Deleted or cleared lines are gone for good: there's no Recycle Bin or undo.

With **Transcribe stashed lines right away** in Settings > Recording,
each line's selection is transcribed in the background as soon as it's
stashed: the stash shows what it says, and opening it shows the
transcript without pressing Enter. It's off by default, since whisper then
runs while you watch, which can slow down a game or other media.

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
   **Shift** keeps its shape, as when cropping a card's picture.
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

## Using it well

### What to watch with

Kodama records whatever the computer's default audio output plays, so
any player works: [mpv](https://mpv.io), VLC, a browser, a game. It
follows the default output when you switch it, e.g. to headphones; audio
sent to another output isn't recorded.
> A switchable output device feature might be a future feature.

- Local files in mpv or VLC are the easiest: nothing is in the way of
  the screenshots, and you can load the episode's Japanese subtitles in
  Kodama too (see [With subtitles](#with-subtitles)).
- In a browser (YouTube, a stream), it works as well. On Windows, if the
  screenshots come out black, turn off hardware acceleration in the
  browser's settings.
- DRM-protected video (Netflix, Amazon Prime Video, Disney+ and the
  like) hasn't been tried with Kodama yet. Browsers usually hide it from
  screenshot programs, so expect black screenshots there.

### Which whisper model

Settings marks one as **Recommended**, by your graphics card. With 3 GB of
video memory or more it's **`large-v3-turbo-q5_0`** (547 MiB). With less, an
integrated GPU, or none, it's **`small`** (466 MiB).

`large-v3-turbo-q5_0` is the more accurate one. In our tests on 150 lines from
three shows ([the full results](docs/transcription-tests.md)),
it got 35 of 50 lines of a loud comedy and 40 of 49 of a calmer drama
right or nearly right, in 0.9 s a line on a GPU and about 4.4 s on a
desktop CPU.

- **`small`** is about 4 times faster on a CPU, but misses the harder
  words a learner looks up (it heard 拒む and 家賃 wrong where the turbo
  models didn't). If it's the one recommended to you and your CPU is fast,
  try `large-v3-turbo-q5_0` too, and keep it if the wait is fine.
- **`large-v3-turbo`** (1.5 GiB) takes about twice as long as
  `large-v3-turbo-q5_0` on a GPU, and wasn't clearly more accurate in our
  tests: 106 of 147 lines right or nearly right, against 104.
- Whatever the model, lines shouted or under loud music come out a lot
  worse. Those are the ones to check by ear, or to take from subtitles.

### What it takes from your computer

Left running with the default settings, about 1% of one CPU core and 90 MB
of memory, and it writes nothing to disk. Transcribing on the CPU uses up to
4 cores until it's done, and the default model takes about 900 MB of memory.
5 minutes after you last used them, the models are freed, and Kodama is back
to about 125 MB. If Kodama is too heavy on a slow laptop, take screenshots
less often in Settings > Recording. The measurements, per setting and model,
are in [docs/performance.md](docs/performance.md).

### Read the text when there is some

Reading text off the screen gets the words exactly as written; whisper
has to guess which kanji it heard. So when the line is on screen (a
visual novel's text box, a game's dialogue, subtitles burnt into the
video), switch the capture to **Screen** (F2) and read it there. Use
**Audio** when there's nothing to read. In a visual novel, do both: read
the line on Screen, and put its voice from Audio on the same card.

If you have the episode's Japanese subtitles as an `.srt` or `.ass` file,
import them with **Subtitles...** (see [With subtitles](#with-subtitles)):
they fix what whisper heard.

### The frequency list

Download it once in Settings > Sources (about 6 MB). Every word you look
up then shows how common it is, e.g. `JPDBv2㋕ 312` for 読む: the lower
the number, the more common. Use it to decide what's worth a card: words
in the first 10,000 or so come up again soon, while a very rare word can
usually wait until you meet it again.
> I usually study words that are under 15,000, or I add them to the deck
> regardless if I think it is a *cool* word...

### Word audio

A card can have the word said on its own, besides the line it came
from, which helps with words said quickly or unclearly in the show. Turn
it on in Settings > Anki:

- tick **JapanesePod101**, which has most common words, or
- give the URL of your own source, e.g. the local audio server Yomitan
  users run (`http://localhost:5050/?term={term}&reading={reading}`).

The recording is fetched when the card window opens; the button beside
the reading plays it, and a box leaves it off the card. A word written in
kana is also looked for under its kanji, e.g. ちょうだい under 頂戴.
There's no audio for single kanji readings: only for words.

### Pitch accent

Every word Kodama knows the pitch of is shown with it: its reading with a
line over the morae said high and under the ones said low, and the
number of the mora the pitch drops after, e.g. `なやむ [2]` for 悩む
(`[0]` is flat). An *odaka* word, whose pitch drops right after its last
mora, ends in a short step down, so 橋 `[2]` and 端 `[0]` don't look the
same.

Cards get the same drawing, in a field of their own. The card window
shows it in its **Pitch** row, drawn on the reading as you type it, and
**On the card** there leaves it off.
A Kodama note type made before Kodama had pitch accents has no field for
it: the first card with one asks whether to add the field, which makes
Anki's next sync a one-way one.

### Readings in compounds

A word's first sound is often voiced when it's the end of a compound
(*rendaku*): 癖 is くせ, but ぐせ in 寝癖. The dictionary has that for the
compounds it lists. People also make their own, like ビビり癖, and looking
up 癖 there only finds くせ, which isn't what you hear. So when the word you
look up in a line comes right after a noun or a verb's stem, and most
compounds like that are voiced, the lookup says so under the word:

> In compounds, often **ぐせ**: 口癖, 女癖, 寝癖

It's what's usual, not a rule: some aren't voiced, so go by what you hear.
After a particle or an adjective (その癖, 悪い癖) nothing is said, since the
sound doesn't change there. Nor is it for a word typed in the main window,
which has no line around it.

Cards get the same line under the word, in a field of their own. The card
window shows it in its **Compounds** row, which is only there when there's
something to say, and **On the card** there leaves it off. As with pitch
accents, a Kodama note type made before this has no field for it, and the
first card with one asks whether to add it. With another note type, choose
a field for it in Settings > Anki.

### Translating lines

The dictionary covers single words. **Translate** (Ctrl+T) in the capture
window translates the whole line, heard or read, with
[MyMemory](https://mymemory.translated.net). It needs no key, and allows
5,000 characters a day for free, or 50,000 if you give it an email address
it can reach you at (Settings > General > **MyMemory email**).

It isn't sent anything until you press Translate. Tick **Translate
automatically** in Settings > General to have every line translated as soon
as it's there.

A line that's been translated keeps its translation, so opening it again,
or going back to it after looking a word up, doesn't count twice: until you
quit, or for as long as the line is stashed.

[DeepL](https://www.deepl.com) translates better, but needs a key of your
own. The free one is enough for watching:

1. Sign up for **DeepL API Free** at [deepl.com/pro-api](https://www.deepl.com/pro-api).
   It allows 500,000 characters a month, many thousands of lines. DeepL
   asks for a card to check who you are, but the free plan isn't
   charged.
2. Copy the key from your DeepL account's **API Keys** page. A free key
   ends in `:fx`, and Kodama uses DeepL's free service for it by itself.
3. Paste it into Settings > General, and choose DeepL in **Translate
   with** there.

With DeepL, every line is translated as soon as it's there. To make the
quota last, untick **Translate automatically** and press Translate (Ctrl+T)
only when you need it.

Both are also in the main window's **+** menu, for what you type there.

Both are told which language the text is in: the one you're learning.

### How cards get into Anki

Anki can't take cards from other programs by itself. The AnkiConnect
add-on lets it: while Anki is open, Kodama hands it each card through
the add-on, and Anki saves it into the deck you chose, like a card you'd
made by hand. So:

- **Anki has to be open** when you press **Add card**. If it isn't,
  Kodama says so, and you can open it and press again.
- The first card makes the **Kodama** note type in Anki: the sentence on
  the front, and with it the word, reading, pitch accent, meaning, the
  line's audio and the screenshot on the back. Long meanings scroll, and
  the picture is the same size on every card: 16:9, with bars beside one
  of another shape. The cards follow Anki's light or dark theme.
- They're set in Kodama's own font, which goes in Anki's media folder with
  the first card: two files, 5 MB together, that sync to your other devices
  once.
- You can restyle the note type in Anki (Tools > Manage Note Types >
  Cards). Kodama then leaves its look alone. One you haven't changed gets
  the new look when a new version of Kodama has one, and so do the cards
  you already made.
- Cards are tagged `kodama`, so you can find them all with `tag:kodama`
  in Anki's browser.
- Sync Anki as usual to get them on your phone.
- A Kodama card needs its word, since Anki doesn't take a card whose first
  field is empty: look one up, or type it in **Word**.
- The app points out *duplicate* cards if it spots one in your deck.
  You can choose to "Add anyway".

## Other languages

Kodama was made for Japanese. It can now be used to learn **Spanish** as
well, with definitions and the app itself in English. This is
**experimental**: it has been tried on Spanish read aloud and on made-up
pictures of subtitles, but not on real shows yet. Please
[say](https://github.com/babianoo/kodama/issues) what's wrong or missing.
More languages are [planned](docs/other-languages.md).

1. Switch the language in Settings > General.
2. The first time, its dictionary is downloaded (Wiktionary's, 22 MB) and
   unpacked, which takes a minute or so, and so is the list that says how
   common each word is (3 MB). Delete that in Settings > Sources, and it
   stays away. The bottom left of the main window
   says how far it is.
3. Choose a deck for it in Settings > Anki. Each language has its own deck,
   note type and fields: Spanish cards get a note type of their own, Kodama
   Spanish, unless you choose another.

Then use Kodama as before. Switch *before* you capture: a capture is
transcribed, read, looked up and translated in the language it was taken
in, and a stashed line in the one it was stashed in, whatever you've
switched to since. A search from another language, made again from History,
switches back to that one.

What's different in Spanish:

- Select whole words, or double-click one. Capitals and the ¿ and ¡ around them don't matter, and
  forms are found: `vivieron` finds vivir, `dímelo` finds decir. A few words
  that go together can be selected too, like `sin embargo`.
- The word people mean comes first: a name after the word it's also written
  like (*Como* after como), and an entry that only says which form of a verb
  something is after the verb.
- The search bar takes English too, offline: `hello` lists hola and other
  words that mean it, the likeliest first. For a word that's also Spanish,
  like `red` (net), the Spanish one comes first, and up to five that mean it,
  like rojo, below. A dictionary downloaded before Kodama could do this has
  to be downloaded again, in Settings > Sources.
- The frequency list is another one: how common words are in film and TV
  subtitles, by their dictionary form. Download it in Settings > Sources
  (3 MB) to see it beside each word, e.g. `Subtitles 111` for hola. It also
  puts the words found by an English one in a better order.
- Cards have no reading, pitch accent or reading in compounds, and there's
  no word audio. jisho.org isn't asked, so without the dictionary nothing can be looked up.
- Reading the screen misses the ¡ at the start of a sentence.
- DeepL takes what you type in the search bar to be Spanish then, and
  Japanese while you're learning that, instead of guessing.

The same whisper and screen reading models are used for every language.

## Troubleshooting

When reporting a problem, say which Kodama you have: its version is at
the top of Settings > Sources, e.g. `0.4.2`, and on Windows in
`kodama.exe`'s Properties > Details too. A version like
`0.4.2-5-g75bc9bd` is a build made 5 changes after 0.4.2; one ending in
`-dirty` was built with changes not yet committed.

**Kodama closes when you open Settings, or when it starts transcribing:**

- Update your graphics drivers (see [Installing](#installing)). That's
  the usual cause: Kodama talks to the graphics card at those moments.
- If it still closes, the next time Kodama starts it offers to show a
  report of what went wrong. Please attach it to an
  [issue](https://github.com/babianoo/kodama/issues).

**"Anki isn't answering"** when adding a card, or no decks to choose in
Settings > Anki:

- Open Anki, and leave it open while you make cards.
- Check that AnkiConnect is installed (Tools > Add-ons in Anki), and
  restart Anki after installing it.
- If Settings was open before Anki, press **Ask Anki again** in
  Settings > Anki to see the decks.

**The shortcut does nothing:**

- Kodama has to be running. The dot at the bottom left of its main
  window is red while it's listening.
- On Windows, if a key is taken by Windows or another app, Settings >
  Shortcuts says so: choose another.
- On Linux, run the bound command in a terminal to see what's wrong,
  e.g. "The app isn't running". If you moved or renamed the AppImage,
  copy the commands from Settings > Shortcuts again and bind them anew.

**The waveform is flat, or nothing is recorded:**

- Check that Settings > Recording has the buffer turned on.
- Kodama records the default output only. If the video plays through
  another one (a second sound card, a headset set up for one app), make
  that one the default.
- On Linux, it needs PulseAudio, or PipeWire with its PulseAudio server
  (`pipewire-pulse`), which most desktops have. `pactl info` shows which
  one runs.

**Transcribing is slow, or a game stutters while it runs:**

- Try `small` in Settings > Speech-to-Text (see
  [Which whisper model](#which-whisper-model)).
- If a game runs short of video memory, untick **Transcribe on the
  GPU**: it's slower, but leaves the game all of it.
- Leave **Transcribe stashed lines right away** (Settings > Recording)
  off while playing.
- Now and then a single line takes 3 to 4 times as long: whisper wrote it
  several times over, so Kodama has it listen again, more thoroughly.

**"The model isn't downloaded"**: download one in Settings >
Speech-to-Text and choose it.

**The screen side reads nothing**: the first time, it has to download
its models (about 30 MB), so it needs the internet once. Drag a
rectangle around the text box, so it reads only the text you want.

**Screenshots are black**: see [What to watch with](#what-to-watch-with).
On Linux, see [Screenshots on Linux](#screenshots-on-linux).

**The capture window takes about 2 s to open on Linux**: the desktop's
screenshot portal is slow (see [Screenshots on Linux](#screenshots-on-linux)).
On Hyprland or Sway, installing grim fixes it.

**Settings were reset**: an unreadable `settings.json` is put aside as
`settings.json.bad` (see [Where files go](#where-files-go)), so you can
copy what you need back.

## Where files go

| What | Windows | Linux |
| --- | --- | --- |
| The program, installed | `%LOCALAPPDATA%\Programs\Kodama` | wherever you put the AppImage |
| `settings.json` | `%APPDATA%\Kodama` | `$XDG_CONFIG_HOME/Kodama` (`~/.config/Kodama`) |
| `history.json` | `%APPDATA%\Kodama` | `$XDG_STATE_HOME/Kodama` (`~/.local/state/Kodama`) |
| Stashed lines | `%APPDATA%\Kodama\stash` | `$XDG_STATE_HOME/Kodama/stash` (`~/.local/state/Kodama/stash`) |
| Whisper models | `%LOCALAPPDATA%\Kodama\models` | `$XDG_DATA_HOME/Kodama/models` (`~/.local/share/Kodama/models`) |
| Screen reading models | the same, in `ocr` | the same, in `ocr` |
| The dictionary it shipped with | `jitendex.kdict`, next to `kodama.exe` | next to `kodama`, or in `../share/kodama` from it (inside the AppImage) |
| A dictionary it updated to | `%LOCALAPPDATA%\Kodama\dictionary` | `$XDG_DATA_HOME/Kodama/dictionary` |
| Another language's dictionary | `wty-es-en.kdict` for Spanish, in the same folder | the same |
| The frequency list, once downloaded | `frequencies.kfreq`, in the same folder; the Spanish one is `frequencies-es.kfreq` | the same |
| A card's audio and picture | Anki's own media folder, through AnkiConnect | the same |
| Start at sign-in | `HKCU\Software\Microsoft\Windows\CurrentVersion\Run`, if ticked when installing | `~/.config/autostart`, if you put it there |

An unreadable `settings.json` is renamed to `settings.json.bad` rather
than overwritten.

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

Hand out `kodama.exe`, `onnxruntime.dll`, `jitendex.kdict` and
`pitch_accents.kpitch` from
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
packages it needs on Ubuntu). It's built on Ubuntu 22.04, so it runs on
systems with glibc 2.35 or newer: Ubuntu 22.04, Fedora 36, Debian 12, Arch
and later. Ubuntu 22.04's compiler is too old for C++23, so it's built with
GCC 14 from the toolchain PPA, with libstdc++ linked into the app.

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

### Publishing a beta

Tag the commit `vX.Y.Z-beta.N`, e.g. `v0.6.0-beta.1`, before building the
installer, since the version comes from the tag. Then publish it on GitHub
as any release, with **Set as a pre-release** ticked. The tag has to be
written exactly like that: the update check reads no other kind of
pre-release (`-beta` without a number, `-rc1`).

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

Configuring also fetches [Kanjium](https://github.com/mifunetoshiro/kanjium)'s
list of pitch accents (`accents.txt`, about 3 MB, CC BY-SA 4.0) from a fixed
commit, checked against its SHA-1, and the build converts it to
`pitch_accents.kpitch` next to the program. Hand it out with the program
too. `--target dictionary` builds it as well; it's fetched only once.

- `-DKODAMA_PITCH_ACCENTS_TXT=<file>` converts an `accents.txt` you
  already have instead.
- `-DKODAMA_PITCH_ACCENTS=OFF` builds none.

### Tests

The parts that don't need an audio device or a window have plain test
executables:

```bash
ctest --test-dir build
```

## Privacy

The app listens to everything your computer plays, so:

- Transcription and reading the screen run locally. Nothing is sent anywhere except what you
  choose to look up or translate (to DeepL or MyMemory, or to Jisho when the
  dictionary on your computer has nothing for it), cards you add to
  your own Anki, and word audio if you turn it on (below). Words found in that dictionary are looked up without
  sending anything.
- With word audio on (Settings > Anki), the word and its reading are
  sent to JapanesePod101, or to the URL you gave, each time the card
  window opens. Both are off until you turn them on.
- When the dictionary is over 30 days old, the app asks jitendex.org
  whether there's a newer one, which sends nothing but the request. The
  Spanish one is asked for, and downloaded when you first pick Spanish, from
  huggingface.co, with its frequency list from githubusercontent.com. That
  sends nothing but the request either.
- At each start, the app asks GitHub whether a newer Kodama has been
  released (a beta asks about newer betas too), and if so says so in the
  main window, with a link to the release. It's the only request Kodama
  makes every time it starts, and it sends nothing but the request: no ID,
  nothing about you or how you use it. Nothing is downloaded or installed.
  Untick **Tell me when a new version is out** in Settings > Sources to
  turn it off.
- The one exception: with DeepL chosen and a key for it, each transcript
  and each text read on the screen is sent to DeepL to translate, without
  asking. Settings > General turns that off. MyMemory only gets them if you
  tick **Translate automatically** while it's chosen.
- An email address given for MyMemory is sent to it with each text it
  translates, and to nobody else.
- Turning the buffer off in Settings > Recording stops it recording.

### Locally kept files:

- The buffer, and the screenshots kept every few seconds, stay in memory
  and are never written to disk, except a clip you add to a card, and
  lines you stash. A stashed line (its audio and screenshots, about 3 MB
  for 30 seconds, and as much again for the screenshots) stays on disk
  until you make a card from it or delete it, and only your user can read
  it. So do the transcripts and translations of it.
- The transcripts of a capture you don't stash are kept in memory until
  their sound is no longer in the buffer, and the last 200 translations
  until you quit.
- The settings file keeps, for each program you read the screen of, the
  name of the program and where the rectangle you drew is, as fractions
  of the screenshot's size. Nothing from the screen itself is kept.
- If Kodama crashes, it saves a report of what went wrong in a `crashes`
  folder (on Windows in `%LOCALAPPDATA%\Kodama`, on Linux in
  `~/.local/share/Kodama`), and offers to show it the next time it starts.
  On Windows a minidump goes with it, which holds part of the app's memory
  at that moment, such as the text it was working on. Nothing is sent: you
  choose whether to attach them to a bug report.

## Known gaps

- On GNOME, and on KDE when KWin doesn't let Kodama take screenshots
  itself, the screenshot portal makes the capture window take about 2 s
  to open.
- On Windows, screenshots use GDI; some hardware-accelerated video may
  come out black. DRM-protected video (Netflix and the like) hasn't been
  tried yet, and probably does too.
- No tray icon yet. Starting at sign-in is chosen in the Windows
  installer, not in Settings.
- Pictures in dictionary entries (a few hundred words have one) aren't
  shown or put on cards.
- Word audio comes only from where you point it (Settings > Anki). The
  card window can play MP3, WAV and FLAC; other kinds still go on the card.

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

The Spanish dictionary isn't shipped but downloaded, when you first pick
Spanish. Its definitions, examples and word forms are from the English
[Wiktionary](https://en.wiktionary.org), by its contributors, under the
[Creative Commons Attribution-ShareAlike 4.0 licence](https://creativecommons.org/licenses/by-sa/4.0/).
[Kaikki](https://kaikki.org) turns Wiktionary's pages into data, and
[wty](https://github.com/yomidevs/wiktionary-to-yomitan) turns that into a
dictionary for Yomitan, under the same licence. Kodama keeps it as
`wty-es-en.kdict`, laid out like the Japanese one, on the same terms, with
a list of the English words in its definitions added for searching.

Without the Japanese dictionary file, or for a search it has nothing for (in
English, say), words are looked up on [jisho.org](https://jisho.org)
instead.

Where a word's pitch falls is from
[Kanjium](https://github.com/mifunetoshiro/kanjium)'s list of pitch
accents, used under the
[Creative Commons Attribution-ShareAlike 4.0 licence](https://creativecommons.org/licenses/by-sa/4.0/).
As Kanjium asks: the pitch accent notation, verb particle data,
phonetics, homonyms and other additions or modifications to EDICT,
KANJIDIC or KRADFILE were provided by Uros O. through his free database.
Kodama packs the list into one file, `pitch_accents.kpitch`, under the
same licence ([src/core/pitch_accent.h](src/core/pitch_accent.h)
describes it).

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
Kodama also puts them in Anki's media folder, unchanged, for its cards.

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

For Spanish it's `frequency.csv` from
[doozan's spanish_data](https://github.com/doozan/spanish_data), used under
the [Creative Commons Attribution-ShareAlike 3.0 licence](https://creativecommons.org/licenses/by-sa/3.0/).
It's made from [FrequencyWords](https://github.com/hermitdave/FrequencyWords)
by Hermit Dave, under
[Attribution-ShareAlike 4.0](https://creativecommons.org/licenses/by-sa/4.0/),
which counts the words of the subtitles on
[OpenSubtitles](https://www.opensubtitles.org). The app downloads it (3 MB,
checked the same way) when you switch to Spanish, or when you press Download,
and keeps each word's place in it in
`frequencies-es.kfreq`, which is under the same licence. The list has its
flaws: *ella* is second, because every *la* and *las* counts as it, and it has
few expressions, so *sin embargo* shows no rank.

## Acknowledgements

Kodama is built with these open-source projects. Thanks to everyone who
makes them:

- [CMake](https://gitlab.kitware.com/cmake/cmake), which builds it
- [GCC](https://gcc.gnu.org/git/?p=gcc.git) and
  [MinGW-w64](https://sourceforge.net/p/mingw-w64/mingw-w64/), which
  compile it
- [FLTK](https://github.com/fltk/fltk), for its windows
- [libcurl](https://github.com/curl/curl), for talking to Anki, DeepL and
  the web
- [nlohmann/json](https://github.com/nlohmann/json), for reading and
  writing JSON
- [libjpeg-turbo](https://github.com/libjpeg-turbo/libjpeg-turbo), for
  reading and saving JPEG images
- [zlib](https://github.com/madler/zlib), for the dictionary's zip and the
  app's own dictionary file
- [pkg-config](https://gitlab.freedesktop.org/pkg-config/pkg-config),
  which finds the libraries when building
- [libpng](https://github.com/pnggroup/libpng), for screenshots from the
  desktop's screenshot portal on Linux

And the optional ones, when a build uses them:

- [Wayland](https://gitlab.freedesktop.org/wayland/wayland)
  (`wayland-client`), for the clipboard under Wayland
- [Fontconfig](https://gitlab.freedesktop.org/fontconfig/fontconfig), to
  use the app's own font on Linux
- [systemd](https://github.com/systemd/systemd) (its sd-bus), for
  screenshots on KDE, GNOME and X11
- Vulkan, to run whisper on the GPU: the
  [Vulkan headers](https://github.com/KhronosGroup/Vulkan-Headers),
  the [Vulkan loader](https://github.com/KhronosGroup/Vulkan-Loader),
  `glslc` from [shaderc](https://github.com/google/shaderc) and
  [SPIRV-Headers](https://github.com/KhronosGroup/SPIRV-Headers)
- [ONNX Runtime](https://github.com/microsoft/onnxruntime), to read text
  on the screen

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
