# Performance (2026-12-23)

What Kodama takes from the computer while it runs: memory, CPU, disk and time, idle and at work, per setting and whisper model. The audio and the screenshots were real, and the app was used the way a user does, through its shortcuts and keys.

## Short answer
- **Idle, it takes next to nothing:** about 1% of one CPU core and 90 MB of memory with the default settings, and it writes nothing to disk.
- **Transcribing on the CPU takes 4 cores** for as long as it lasts, which is as many as it uses: 11 to 13 s for an 8 s line with the default model on our slow test machine, 2 to 3 s with *small*. The model takes the memory: about 900 MB for the default one.
- **It gives the memory back.** 5 minutes after a capture it's at 116 to 127 MB, whatever the model.
- **It doesn't leak.** Memory stops growing after the first capture.
- **The tests found two problems in the app,** both fixed now: it kept over 400 MB for good after the first capture, and it didn't start under Wayland without a keyboard. See [What the tests found](#what-the-tests-found).

## How we tested
- **Machine.** A cloud VM with 4 cores of an Intel Xeon at 2.3 GHz, 16 GB of memory, a fast disk and no GPU, running Ubuntu 24.04. It's slower than a desktop: the i3-12100F of the [transcription tests](transcription-tests.md) takes about 4.4 s for a 4.7 s line.
- **Build.** Linux, the CPU only (`-DKODAMA_GPU=OFF`), otherwise like the AppImage's: FLTK 1.4.5, onnxruntime 1.31.1, AVX2.
- **Desktop.** Sway on a virtual 1920×1080 screen (3840×2160 for 4K), screenshots by grim, PulseAudio playing Japanese speech in a loop. The screen showed a colourful picture with two lines of Japanese subtitles.
- **Memory** is the resident memory (RSS), in MB of 1024 × 1024 bytes. It counts libraries shared with other programs, about 30 MB.
- **CPU** is in percent of one core. It includes grim, which Kodama runs for each screenshot.
- **Which version.** All of it is of the app with the fixes below, unless it says before.

## Idle
The main window open and speech playing, for 60 s (25 s at 4K), once the buffer was full (at 4K, the 30 s one).

| Settings > Recording | Screen | CPU | Memory | Wakeups a second |
|---|---|---|---|---|
| Buffer off | 1080p | 0% | 76 MB | 0.3 |
| 30 s, no screenshots | 1080p | 0.2% | 87 MB | 45 |
| 10 s, a screenshot every 3 s | 1080p | 1.2% | 85 MB | 54 |
| **30 s, a screenshot every 3 s** (default) | 1080p | **1.3%** | **88 MB** | 50 |
| 120 s, a screenshot every 3 s | 1080p | 1.2% | 114 MB | 53 |
| 30 s, a screenshot every 1 s | 1080p | 3.2% | 93 MB | 64 |
| 120 s, a screenshot every 1 s | 1080p | 3.1% | 133 MB | 59 |
| 30 s, a screenshot every 3 s | 4K | 3.8% | 90 MB | 57 |
| 30 s, a screenshot every 1 s | 4K | 10.2% | 93 MB | 78 |

- **The screenshots are most of the cost,** not the audio. On a slow laptop with a 4K screen, taking them less often is what helps.
- **A longer buffer costs only memory,** and not much.
- **Nothing was written to disk** in any of them.

## Capturing and transcribing
Three captures in a row for each model, each of the same three 8 s clips of speech, with the default settings at 1080p. Each capture also reads the screen.

| Model | Transcribing 8 s | Window open | Highest | 5 min after closing |
|---|---|---|---|---|
| none, only reading the screen | – | 172 MB | 269 MB | 116 MB |
| tiny | 0.4–0.6 s | 329 MB | 407 MB | 127 MB |
| small | 2.2–3.1 s | 792 MB | 889 MB | 126 MB |
| **large-v3-turbo-q5_0** (default) | 11.0–13.1 s | 882 MB | 979 MB | 125 MB |
| large-v3-turbo | 9.2–12.5 s | 1,884 MB | 1,981 MB | 125 MB |

At 4K, without a model: 201 MB with the window open, 334 MB at the highest.

- **The capture window opens in about 0.1 s,** 0.15 s at 4K. The model is loaded and the screen read about 0.4 s after the shortcut, or 0.6 to 1.1 s the first time, when the model comes from the disk. A slower disk takes longer.
- **The models are freed 5 minutes after they were last used,** whisper's and those that read the screen. Closing the window alone frees only about 20 MB. After that, the next capture loads them again: a tenth of a second for the ones that read the screen.
- **The full large-v3-turbo wasn't slower than the quantized one** on this CPU. It only takes twice the memory.
- **Times vary by about a quarter from run to run** on this VM.

## Over time
- **25 captures in a row** (with *tiny*): 255 MB after the first, and 255 MB after the last. The number of open files didn't change.
- **12 captures, with the models freed after each:** 112 MB after the first, 115 MB after the last. This was a build that frees them after 2 s rather than 5 minutes.
- **100 lookups:** from 76 to 82 MB in the first 20, then no more. A lookup takes about 6 ms of CPU.
- **12 stashed lines in a row:** no growth.

## Disk
| What | Size |
|---|---|
| The program, with onnxruntime | 36 MB |
| The dictionary and pitch accents | 31 MB |
| The models that read the screen | 30 MB |
| The default whisper model | 547 MB |
| A stashed line, 30 s buffer | 5 MB |
| A stashed line, 120 s buffer | 20 MB |

- **The stash is the only thing that keeps growing:** 100 lines are about 500 MB, and nothing deletes them but the user. Stashing takes less than 0.1 s, or about 0.11 s with a 120 s buffer.

## Starting, and updating the dictionary
- **Starting:** the window is there after 0.05 s, or 0.1 s when nothing is in the system's disk cache.
- **Converting a new dictionary** takes 33 s on one core and 195 MB of memory at most. It was measured with `make_dictionary`, which runs the same code as the app's update.

## What the tests found

### Memory stayed high after a capture (fixed)
Every capture reads the screen in the background, also one opened on Audio. Whisper's model was freed after 5 minutes, but the memory hardly went down:

| Model | 5 min after closing, before | Now |
|---|---|---|
| none | 415 MB | 116 MB |
| tiny | 424 MB | 127 MB |
| small | 458 MB | 126 MB |
| large-v3-turbo-q5_0 | 444 MB | 125 MB |
| large-v3-turbo | 462 MB | 125 MB |

Three things kept it, and each took a fix of its own:

- **onnxruntime's arena** kept what a reading takes for the next one. It's off now (`DisableCpuMemArena()` in `src/core/text_reader.cpp`).
- **The models that read the screen** were never freed. They are now, 5 minutes after the last reading (`ScreenPane::UNLOAD_AFTER`).
- **glibc,** Linux's memory allocator, kept much of what the app freed. It gives big blocks back at once when a program starts, but stops doing so after the first few. Now it always does, and it's asked for the rest once the models are freed (`src/core/heap.h`). Windows has another allocator, which wasn't tested.

**Freeing the models alone made it worse.** Without the third fix, each time they were freed and loaded again left about 50 MB more behind, up to 430 MB after 10 captures, where never freeing them stayed at 220 MB. So anything that frees something big has to be measured over many rounds, not one.

**What it costs:**
- Without the arena, reading a 1080p screen takes a median of 178 ms instead of 169, and a 4K one 174 instead of 161 (40 readings each, the two versions taking turns).
- Giving big blocks back at once takes about 9 ms more CPU for each 4K screenshot: 6.3% of a core instead of 5.4% with one every second, without grim's share. With the default settings at 1080p it's about 0.1%.

### Kodama didn't start without a keyboard (fixed)
Under Wayland, `src/ui/clipboard.cpp` asked for the keyboard without checking there was one. When none had been plugged in since login, as on a tablet, that's an error that ends the connection, and Kodama closed as it started. It now waits until the desktop says there's a keyboard.

## Limits of this test
- **Linux only.** Windows takes its screenshots and records its audio another way, so its idle numbers can differ.
- **No GPU,** so nothing about video memory or the GPU's speed.
- **One virtual machine,** shared with others, so times vary. Memory hardly does.
- **No Anki, word audio or translations.**
- **A picture that stands still** was on the screen. The size of a screenshot, and so of the buffer and the stash, depends on what it shows: these were about 220 KB each.
- **About ten minutes at most for each run,** not a whole day of use.
