# Performance (2026-12-23)

What Kodama takes from the computer while it runs: memory, CPU, disk and time, idle and at work, per setting and whisper model. The audio and the screenshots were real, and the app was used the way a user does, through its shortcuts and keys.

## Short answer
- **Idle, it takes next to nothing:** about 1% of one CPU core and 110 MB of memory with the default settings, and it writes nothing to disk.
- **Transcribing on the CPU takes 4 cores** for as long as it lasts, which is as many as it uses: 12 to 13 s for an 8 s line with the default model on our slow test machine, 2 to 3 s with *small*. The model takes the memory: about 1 GB for the default one.
- **It doesn't leak.** Memory stops growing after the first few captures.
- **After the first capture it stays at about 220 MB,** or up to about 330 MB once a whisper model has been loaded and freed again, rather than going back to 110 MB. The models that read the screen are never freed.
- **The tests found two bugs in the app,** both fixed now: reading the screen held on to 120 to 200 MB more than it does now, and Kodama didn't start under Wayland without a keyboard. See [What the tests found](#what-the-tests-found).

## How we tested
- **Machine.** A cloud VM with 4 cores of an Intel Xeon at 2.3 GHz, 16 GB of memory, a fast disk and no GPU, running Ubuntu 24.04. It's slower than a desktop: the i3-12100F of the [transcription tests](transcription-tests.md) takes about 4.4 s for a 4.7 s line.
- **Build.** Linux, the CPU only (`-DKODAMA_GPU=OFF`), otherwise like the AppImage's: FLTK 1.4.5, onnxruntime 1.31.1, AVX2.
- **Desktop.** Sway on a virtual 1920×1080 screen (3840×2160 for 4K), screenshots by grim, PulseAudio playing Japanese speech in a loop. The screen showed a colourful picture with two lines of Japanese subtitles.
- **Memory** is the resident memory (RSS), in MB of 1024 × 1024 bytes. It counts libraries shared with other programs, about 30 MB.
- **CPU** is in percent of one core. It includes grim, which Kodama runs for each screenshot.
- **Which version.** The capture tables are of the app with both fixes. The idle, stash, startup, lookup and 4K numbers were measured just before them; the fixes don't touch what those run, except reading the screen, so no memory is given for 4K captures.

## Idle
The main window open and speech playing, for 60 s (25 s at 4K), once the buffer was full (at 4K, the 30 s one).

| Settings > Recording | Screen | CPU | Memory | Wakeups a second |
|---|---|---|---|---|
| Buffer off | 1080p | 0% | 78 MB | 0.3 |
| 30 s, no screenshots | 1080p | 0.2% | 86 MB | 43 |
| 10 s, a screenshot every 3 s | 1080p | 0.9% | 97 MB | 50 |
| **30 s, a screenshot every 3 s** (default) | 1080p | **1.0%** | **110 MB** | 48 |
| 120 s, a screenshot every 3 s | 1080p | 1.0% | 133 MB | 47 |
| 30 s, a screenshot every 1 s | 1080p | 2.5% | 113 MB | 57 |
| 120 s, a screenshot every 1 s | 1080p | 2.4% | 148 MB | 54 |
| 30 s, a screenshot every 3 s | 4K | 3.7% | 135 MB | 52 |
| 30 s, a screenshot every 1 s | 4K | 9.7% | 140 MB | 72 |

- **The screenshots are most of the cost,** not the audio. On a slow laptop with a 4K screen, taking them less often is what helps.
- **A longer buffer costs only memory,** and not much.
- **Nothing was written to disk** in any of them.

## Capturing and transcribing
Three captures in a row for each model, each of the same three 8 s clips of speech, with the default settings at 1080p. Each capture also reads the screen.

| Model | Transcribing 8 s | Window open | Highest | 5 min after closing |
|---|---|---|---|---|
| none, only reading the screen | – | 218 MB | 304 MB | 220 MB |
| tiny | 0.3–0.4 s | 382 MB | 449 MB | 277 MB |
| small | 2.2–2.8 s | 865 MB | 933 MB | 314 MB |
| **large-v3-turbo-q5_0** (default) | 12.6–13.0 s | 977 MB | 1,044 MB | 327 MB |
| large-v3-turbo | 11.7–12.6 s | 1,976 MB | 2,044 MB | 325 MB |

- **The capture window opens in about 0.1 s,** 0.15 s at 4K. The model is loaded and the screen read about 0.4 s after the shortcut, or 0.5 to 1 s the first time, when the model comes from the disk. A slower disk takes longer.
- **The model is freed 5 minutes after it was last used,** as it should be. Closing the window alone frees nothing.
- **The full large-v3-turbo wasn't slower than the quantized one** on this CPU. It only takes twice the memory.
- **Times vary by about a quarter from run to run** on this VM. An earlier round had the default model at 10.5 s and large-v3-turbo at 9.5 s.

## Over time
- **25 captures in a row** (with *tiny*): 325 MB after the first, 327 MB after the second, 329 MB after the last. The number of open files didn't change.
- **100 lookups:** from 80 to 84 MB in the first 20, then no more. A lookup takes about 5 ms of CPU.
- **12 stashed lines in a row:** no growth after the third.

## Disk
| What | Size |
|---|---|
| The program, with onnxruntime | 36 MB |
| The dictionary and pitch accents | 31 MB |
| The models that read the screen | 30 MB |
| The default whisper model | 547 MB |
| A stashed line, 30 s buffer | 5 MB |
| A stashed line, 120 s buffer | 20 MB |

- **The stash is the only thing that keeps growing:** 100 lines are about 500 MB, and nothing deletes them but the user. Stashing takes about 0.05 s, 0.08 s with a 120 s buffer.

## Starting, and updating the dictionary
- **Starting:** the window is there after 0.05 s, or 0.1 s when nothing is in the system's disk cache.
- **Converting a new dictionary** takes 33 s on one core and 195 MB of memory at most. It was measured with `make_dictionary`, which runs the same code as the app's update.

## What the tests found

### Reading the screen kept its memory (fixed)
Every capture reads the screen in the background, also one opened on Audio. onnxruntime sets memory aside for that in an "arena", which it keeps for the next time. Whisper's model is freed after 5 minutes, but the arena never was.

| Model | 5 min after closing, before | Now |
|---|---|---|
| none | 415 MB | 220 MB |
| tiny | 424 MB | 277 MB |
| small | 458 MB | 314 MB |
| large-v3-turbo-q5_0 | 444 MB | 327 MB |
| large-v3-turbo | 462 MB | 325 MB |

- **The fix:** the arena is off (`DisableCpuMemArena()` in `src/core/text_reader.cpp`).
- **What it costs:** a median of 178 ms instead of 169 to read a 1080p screen, and 174 instead of 161 for 4K (40 readings each, the two versions taking turns).
- **What didn't work:** freeing the models each time the capture window closes. Memory grew with every capture, from 139 to 316 MB over five, as it was set aside and given back in pieces.

### Kodama didn't start without a keyboard (fixed)
Under Wayland, `src/ui/clipboard.cpp` asked for the keyboard without checking there was one. When none had been plugged in since login, as on a tablet, that's an error that ends the connection, and Kodama closed as it started. It now waits until the desktop says there's a keyboard.

## What could be better
- [ ] **Free the models that read the screen** after some minutes without a capture, as whisper's is. They're most likely the bulk of the 110 MB that the first capture still adds for good. Not each time the window closes: see above.

## Limits of this test
- **Linux only.** Windows takes its screenshots and records its audio another way, so its idle numbers can differ.
- **No GPU,** so nothing about video memory or the GPU's speed.
- **One virtual machine,** shared with others, so times vary. Memory hardly does.
- **No Anki, word audio or translations.**
- **A picture that stands still** was on the screen. The size of a screenshot, and so of the buffer and the stash, depends on what it shows: these were about 220 KB each.
- **About ten minutes at most for each run,** not a whole day of use.
