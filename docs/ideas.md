# Ideas for later

Things to add or improve, none of them started or promised. Take one out when it's built.

How each could be built, and in what order: [ideas-plan.md](ideas-plan.md).

## From trying 0.6.0-beta.2 (2026-12-23)
The first feedback from someone new to the app, who tried the beta on a show. *Today* is what the app does now, from the code.

### New features
- **Live subtitles.** Kodama keeps transcribing while the show plays, so any line can be translated or looked up right away without capturing it first.
  - *Why:* it would open Kodama to beginners too. They don't understand as much yet, but hearing a word a few times while seeing what it means makes it stick.
  - *Where:* in a window, or in an overlay on the video. The tester would rather have the window on a second monitor, to listen more than read, so offer both.
  - *Today:* nothing like it. Whisper only runs on a selection, when asked, or on a stashed line.
  - *To work out:* where one line ends and the next starts (whisper.cpp comes with voice detection, which the app doesn't use yet), and how to keep up. The default model takes 0.9 s a line on a GTX 1050 Ti but 4.4 s on a desktop CPU ([tests](transcription-tests.md)), so it may need a GPU. Translating every line would also use up a DeepL key's quota faster.
- **Transcribe as soon as the capture opens.** A setting so the capture shortcut transcribes the selection by itself, without pressing Enter.
  - *Today:* only stashed lines can do this (Settings > Recording > Transcribe stashed lines right away).
  - *To work out:* it depends on selecting the line by itself (the first improvement below), or it often transcribes the wrong part.
- **The capture shortcut as an overlay.** Instead of opening the capture window with its waveform, the shortcut shows the line's transcript at the bottom of the screen, like a subtitle, with the translation if that's on. It's a smaller step than live subtitles, since it's one line at a time, and could use the same overlay.
  - *Today:* the shortcut always opens the capture window, in front of the video.
  - *To work out:* how to get from the overlay to a lookup or a card (a click could open the capture window on that line), keeping the overlay out of the screenshots for cards and screen reading, games in exclusive fullscreen, which other windows can't be drawn over, and Wayland, where an ordinary window can't put itself on top. It needs automatic transcription, above.
- **Say which form a word is in.** The tester liked that looking up an inflected word shows its dictionary form, and would like to see the rest too: how it got from one to the other, e.g. 帰りたい is 帰る with たい, "want to", or that `vivieron` is "they" and the past of `vivir`. A table of all the word's forms could come after that. Both would be off until turned on in the settings, so entries stay short for whoever doesn't need them.
  - *Today:* only the dictionary form is shown. In Japanese, `deinflect()` already works out the steps (`Deinflection::steps`), but nothing shows them. The Spanish dictionary says it too ("third-person plural indicative preterite"), but the import only keeps the word the form is of, so its file would have to be made again.
  - *To work out:* a table needs the rules the other way round for Japanese, from the dictionary form to the others. For Spanish, the forms are in the dictionary, but would have to be found from their verb.

### Improvements
- **Fill in the card's word without selecting it.** When the whole line was a single word, the card came up with no word or meaning, and it looked like they had to be typed in. A line that's one word could be looked up by itself. For any other, the card window could say to go back and select the word.
  - *Today:* a card only gets a word and its meaning once it's selected in the text. The panel says "Select a word in the text to look it up", but with a DeepL key the translation takes its place at once. The card window then says "Type the card's word first", which points the wrong way.
- **Select the line, not the last 8 seconds.** A capture starts with a fixed length selected at the end, and a stashed line is transcribed from only that part, so a longer or earlier line is cut off or missed. Voice detection could find where the speech starts and ends.
  - *Today:* the length can be changed in Settings > Recording (Selected at first), but it's the same for every line.
- **Make automatic translation easier to find.** It was asked for as a new button, though it's there and on by default with a DeepL key. A switch in the capture window, beside the transcript, would show it, and the one for automatic transcription could go next to it.
- **Say which whisper model to take, in Settings.** Which one to pick, and how `large-v3-turbo` differs from `large-v3-turbo-q5_0`, had to be asked. Settings > Speech-to-Text could mark the recommended one, perhaps by the GPU found, and say in a few words what each is for.
  - *Today:* it lists names and sizes, with one tooltip saying larger is more accurate but slower. The advice is in the README and the help window.
- **Show how it works on the first start.** "So how does this work?" came right after installing, and the stash shortcut had to be guessed later. A short first-run guide could go through the model, the two shortcuts and a first capture.
  - *Today:* the main window shows the shortcuts until the first search, and the help window explains the rest.
- **Translating without a DeepL account.** DeepL asks for billing details, an address among them, even for the free plan, which put the tester off. The capture window could offer MyMemory when there's no key.
  - *Today:* MyMemory is only in the main window. It translates less well, and allows a few thousand characters a day.
- **Say that cards need the Anki desktop app.** Whether it had to be downloaded, or the web version would do, had to be asked. The README and Settings > Anki could say it: AnkiConnect is an add-on for the desktop app, so AnkiWeb alone isn't enough, but cards synced from the desktop can be reviewed there or on a phone. Everything but cards works without Anki.
  - *Today:* the README says Anki has to be open with AnkiConnect, but not that it means the desktop app.

### For fun
- **A sombrero for the logo.** Typing "spanish" in the settings, or something like it, swaps the acorn's cap for a sombrero in the app's icon.
  - *To work out:* only the icons of a running Kodama can change (its windows, the taskbar, the title bar's logo). The one on the `.exe` and its shortcuts is built in. It needs a drawing of its own for the light and the dark theme, and a small one that still reads at 16 px.
