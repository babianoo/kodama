# Other languages: what was found, and the plan (2026-12-22)

How to get Kodama to teach more than Japanese, with **Chinese, Korean and Spanish** first. This is about the language being *learnt*: definitions and the interface stay in English.

**Built so far (2026-12-23): the groundwork and Spanish,** steps 1 and 3 of [the plan](#the-plan), as an experimental feature. [What was built](#what-was-built) says how it differs from the plan. Chinese and Korean aren't started. The findings below are from before, so what they say breaks in every language or in Spanish is how it was then.

## Short answer
- **Order: shared groundwork, then Chinese, Spanish, Korean.** Each one reuses what the last one built. Chinese needs the least, Korean the most.
- **Speech needs almost nothing.** Every whisper model the app offers is multilingual, and it heard clearly read sentences well: 0.9 to 6.9% of the letters wrong with the default model, not counting two lines it repeated.
- **The dictionary importer already reads other languages' files,** the full ones too. Lookup and meanings need work after that.
- **Spanish needs no grammar rules of its own.** The dictionary lists nearly every form: 99.6% of the words in real sentences were found whole.
- **Korean does.** About a fifth of its verbs and adjectives weren't found.
- **Screen reading covers Chinese and Spanish, but not Korean,** which needs a second recognition model. That model works well.
- **The font is the first thing a user would see break.** It has no Hangul, and lacks characters as common as 你 and 这.

## How it was checked
- **Kodama's own code** (`src/core/`) was compiled into a small test program and given Spanish, Korean and Chinese text.
- **Dictionaries**, all put through `import_dictionary()`:
  - the full Spanish, Korean and Chinese ones from [wty](https://github.com/yomidevs/wiktionary-to-yomitan) (Wiktionary in Yomitan's format), of 2026-12-13
  - all 125,405 entries of CC-CEDICT, of 2026-11-11, from [Ubuntu's package](http://archive.ubuntu.com/ubuntu/pool/universe/c/cc-cedict/). A script turned them into Yomitan's format, so the ready-made Yomitan build itself wasn't tried.
  - short lists written by hand, to see what happens to a word the dictionary hasn't got
- **Sentences to look words up in:** the transcripts of [FLEURS](https://huggingface.co/datasets/google/fleurs), which are from Wikipedia-like articles. Korean results were compared with what [Kiwi](https://pypi.org/project/kiwipiepy/), a Korean analyser, says the word is. It makes mistakes too, so those numbers are rough.
- **OCR:** 30 pictures per language, read with the app's own `TextReader` and the exact model files it downloads. They're 1280x720 photographs with one or two white, black-edged subtitle lines drawn on, slightly blurred and saved as JPEG. **They aren't real screenshots.**
- **Speech:** 20 FLEURS clips per language of 3 to 12 s, through the app's own `Transcriber` on the CPU. It's people **reading aloud** in a quiet room: easier than a show, with no music and no shouting.
- **Font:** the characters in `IBMPlexSansJP-Regular.ttf` were counted.

What's marked *from the code* below was read, not run.

## What works already
- **Speech.** `"ja"` is only passed in three places: `audio_pane.cpp`, `stash_transcriber.cpp` and `main_window.cpp`.
- **Importing.** Every dictionary was read unchanged, and none is too big (see [Size and speed](#size-and-speed)).
- **Inflected forms the dictionary lists.** wty writes them as rows that point at the dictionary form, which is what Jitendex does for other spellings, so the importer takes them as redirects:
  - `vivieron`, `vivía`, `viviendo` → `vivir`
  - `읽었어요`, `읽습니다` → `읽다`
  - `fue` → both `ir` and `ser`
- **Finding a word at the start of a selection.** `中国人都喜欢` finds `中国人`, and `학교에서` finds `학교`. Stepping through 150 Chinese sentences word by word, there was no place where CC-CEDICT had nothing.
- **OCR for Chinese and Spanish.** All but 1 of the 3,666 common simplified characters checked are in the model's list, and every Spanish letter. `¡` isn't.

### Size and speed

| Dictionary | Zip | Kodama's file | Rows | Import | Memory | Opening |
|---|---|---|---|---|---|---|
| CC-CEDICT | – | 6.8 MB | 203,426 | 4 s | 15 MB | 0.06 s |
| wty Spanish | 22.4 MB | 28.3 MB | 1,489,591 | 34 s | **89 MB** | 0.3 s |
| wty Korean | 7.6 MB | 9.6 MB | 434,249 | 9 s | 27 MB | 0.1 s |
| wty Chinese | 21.5 MB | 26.6 MB | 349,061 | 21 s | 24 MB | 0.1 s |

A lookup takes about 1 ms, 5 ms at worst. Importing Spanish takes 571 MB of memory while it runs. So only the language in use should be kept open.

### Reading the screen

| | Letters wrong | Read exactly | Two lines glued together |
|---|---|---|---|
| **Chinese** | 0.1% | 29 of 30 | (written without spaces) |
| **Spanish** | 0.0% | 30 of 30 | 6 of 30 |
| **Korean**, with its own model | 1.0% | 22 of 30 | 25 of 27 |
| **Korean**, with today's model | Nothing usable, e.g. `合。` | | |

Spaces aren't counted. In half of the Chinese and Spanish pictures, the windows of a building behind the text were read as a few characters too (`美啤派`). Selecting the text's part of the screen avoids that. The Korean model didn't do it.

### Speech

| | small | large-v3-turbo-q5_0 (the app's default) |
|---|---|---|
| **Spanish** | 1.8% of letters wrong, 19 of 20 right or close | 0.9%, 19 of 20 |
| **Korean** | 7.7%, 13 of 20 | 4.2%, 17 of 20 |
| **Chinese** | 11.1%, 13 of 20 | 6.9%, 15 of 20 |

*Close* is at most 10% wrong, as in [transcription-tests.md](transcription-tests.md), but by letters or characters rather than by sound. So a Chinese word written with another character of the same sound counts as wrong here, and so does `10` for `diez`. Simplified and traditional count as the same.

**The default model repeated the line in 2 of the 60 clips,** one Spanish (twice) and one Chinese (five times). Those two are left out of its percentages: with them, it's 5.2% for Spanish and 25.5% for Chinese. It's the "Repeats" problem the Japanese tests found, and the shortened window (`audio_context()`) causes it: with the full 30-second window, both clips came out once, in 2 to 3 times the time. The app now does that by itself for such a line.

**Chinese comes out in a mix of scripts.** With `small`, 11 of 20 clips had traditional characters in them, though the speakers are from the mainland. With the default model, none did. Starting whisper off with a sentence in the wanted script settles it: `以下是普通话的句子。` gave simplified in all 20, and `以下是普通話的句子。` gave traditional in all 20, though one kept a few simplified characters. Either way, it made about as many mistakes as before.

## What breaks

### In every language
- **jisho.org is asked when nothing is found** (`look_up_word()`), which would answer Chinese text with Japanese words. *From the code.*
- **wty's meanings come out as grammar and etymology notes.** `plain_senses()` looks for Jitendex's `sense` and `glossary` marks. wty's are `glosses`, with the parts of speech as `tag`s inside each one.
- **Saved DeepL translations are found by their text alone** (`HistoryStore::cached_translation()`), so the same word in two languages would share one. *From the code.*
- **MyMemory is always told the text is Japanese** (`langpair=ja|en`). DeepL is told nothing and guesses, which is risky for a short line of only 漢字. *From the code.*
- **Subtitles that aren't in UTF-8 are refused.** Only Shift-JIS and EUC-JP are tried, and the right one is picked by counting hiragana. *From the code.*

### By language

| | Chinese | Spanish | Korean |
|---|---|---|---|
| **Font** | 2,399 of the 3,755 most common simplified characters; 4,519 of 5,401 traditional ones; no ā, ǎ and most other pinyin tone marks | Has everything | 0 of 11,172 syllables |
| **OCR model** | Reads it | Reads it, but not `¡` | 0 syllables |
| **Lines joined** (`join_lines()`, `match_subtitles()`) | Right, without spaces | `No sé quéestá pasando` | `나는 학교에갔어요` |
| **A short word after `?` or `!`** (`tidy_line()`) | Kept | `¿Qué? Sí` loses `Sí` | `가자! 응` loses `응` |
| **Words whisper is unsure of** (`make_transcript()`) | Not tested | Only `ón` of `canción`, `ma` of `mañana` | Not tested |

### Lookup, in the full dictionaries

**Chinese: the wrong entry often comes first.** CC-CEDICT lists surnames and old variants before the everyday word, and a card gets the first entry. `和` gives "old variant of 和", then "surname He", then "and". This happens to 111 of 463 very common characters.

**Spanish: nearly everything is there.**

| | Found whole | Cut short |
|---|---|---|
| 1,395 different words | 99.6% | 6 words: `km` → `k`, `cacahuates` → `cacahuate` |
| 67 words with a capital, at the start of a sentence | 6; **61 in lower case** | The rest |

`Hola` even finds the letter `H`. Of 30 spoken forms with a pronoun on the end, like `ayúdame`:
- 26 give the verb, but after an entry that only says it's the imperative of `ayudar` with `me`
- 2 give it first: `dámelo`, and `contártelo` by luck, cut down to `contá`
- 2 give something else: `dímelo` → the letter `d`, `díselo` → `diésel`

**Korean: verbs are the weak spot.**

| In written sentences | Right word first | Right word lower down | Something else, or nothing |
|---|---|---|---|
| 879 nouns and adverbs | 86%, and 7% a longer word that starts with it | | 7% |
| 162 nouns with `하다` or the like | 91% | | 9% |
| 241 verbs and adjectives | **68%** | 10% | **22%** |

Of 40 spoken forms, 28 give the right word first, 8 lower down, and 4 nothing: `했잖아`, `했는데`, `왔구나` and `봤거든`. Those are everyday endings. Most of the nouns that fail aren't in Wiktionary, like `시가지` and `정확도`.

**A word the dictionary hasn't got is cut short until something fits,** e.g. `desayuno` → `des` with a list that lacks it. That's right for Japanese, Chinese and Korean particles, but in Spanish it cuts words in half.

## The plan

### 1. Groundwork (built)
Japanese has to behave exactly as before.
- **`core/language.h`:** one table with a row per language: its id, name, whisper, DeepL and MyMemory codes, dictionary, font, OCR model, and whether it puts spaces between words. What can't be a table entry, like `deinflect()`, is a `switch`. Nothing more elaborate.
- **The language is an argument** to lookup, transcription, translation and OCR, not a global. A worker thread still running when the user switches would otherwise finish in the wrong language.
- **It's saved with each search and each stashed line.** One without it is Japanese. A stashed line is transcribed and looked up in the language it was stashed in.
- **Each language has its own Anki deck, note type and fields.** The settings under `anki` today stay as the Japanese ones, so old files load with nothing to convert. The other note types have no pitch accent field, and a font of their own.
- **A switch in the main window,** also in Settings.
- **Dictionaries and fonts are downloaded when a language is first picked,** as the OCR models are now. Only Japanese is shipped, so the installer doesn't grow.
- **jisho.org is only asked for Japanese.**

*Done when:* all the tests pass unchanged, and settings, history and stash files from before load as they did.

### 2. Chinese
- Dictionary: [CC-CEDICT for Yomitan](https://github.com/MarvNC/cc-cedict-yomitan), built daily.
- Surnames, variants and "see ..." entries go after the everyday word.
- A Chinese font, checked for pinyin's tone marks too.
- A choice of simplified or traditional, which whisper follows when its prompt is written in it (see [Speech](#speech)).
- No "Same reading" list: too many Chinese words share a reading for it to help.
- Subtitles in GB18030 and Big5.

*Done when:* a line from a show can be captured, looked up and made into a card, with no missing characters.

### 3. Spanish (built)
- Dictionary: wty's Spanish–English one, with `plain_senses()` reading its meanings.
- Lookup tries whole words only, and ignores capitals. `¿` and `¡` are taken off with the other punctuation.
- `join_lines()` and `match_subtitles()` put a space between lines, and `tidy_line()` keeps short words.
- `make_transcript()` treats accented letters as letters.
- An entry that only says a word is a combined or inflected form goes after the verb it's from.
- No `deinflect()`: at most a rule for two pronouns at once, like `dímelo`.
- Subtitles in Windows-1252.

*Done when:* everything Spanish in the tables above comes out right, each with a test.

### 4. Korean
- Dictionary: wty's Korean–English one. [KRDICT](https://github.com/Samuihasu/krdict-yomichan) is written for learners, and its licence allows it. Worth comparing on the nouns wty lacks.
- A Korean font.
- PaddleOCR's [Korean recognition model](https://huggingface.co/PaddlePaddle/korean_PP-OCRv5_mobile_rec_onnx), PP-OCRv5 mobile (13.4 MB, Apache 2.0). `TextReader` takes its files as they are. It's for reading only: finding the lines stays with the model there is. `TextReader` then has to change models with the language.
- A Korean `deinflect()` for endings the dictionary doesn't list. It has to take syllables apart into letters: 갔 is 가 + ㅆ. The spoken endings above come first, and 있다, 않다 and 하다 with any ending.
- Subtitles in CP949.
- Spaces between lines come from the Spanish step.

*Done when:* everything Korean in the tables above comes out right, each with a test.

### 5. More languages
French, German, Italian and Portuguese should mostly be a new row in the table, with wty's dictionary, plus what's particular to each: `l'homme` in French, separable verbs in German.

Four questions say what any new language takes:
1. Does it put spaces between words?
2. Does it inflect?
3. Does the font have its characters?
4. Can the OCR model read them?

### Left out for now
Searching by pinyin, colours for tones, frequency lists (Spanish has one now), word audio, Cantonese, and an interface in other languages.

## What was built
Steps 1 and 3, with these differences from the plan:

**Groundwork**
- `core/language.h` has no column for the font or the OCR model yet: they'd say the same for both languages. They come with the first language that needs others.
- The language is a setting, `general.language`, and is switched in Settings > General only: the main window's switch was taken out again. Each other language's Anki deck, note type and fields are under `languages.<id>` in `settings.json`; Japanese's stay under `anki`.
- **Going back to 0.5.6** works: it loads every file this version saves, checked with its own code. But it leaves out what it doesn't know when it saves a file itself. So the other languages' decks and the language picked are forgotten, and their searches become Japanese ones. Stashed lines keep their language.
- An entry or stashed line in a language a version doesn't know is skipped, not taken for Japanese. A stashed one stays on disk.
- A capture keeps the language it was taken in while its window is open. Making a search again from History switches the app to that search's language.
- DeepL is told the language in Japanese too. So text in another language, typed in the search bar, is no longer recognised as such.
- The dictionary file now keeps what its tags stand for (`masc`: masculine), from the zip's tag banks.

**Spanish, on the full dictionary of 2026-12-13**
- **Pronouns:** most forms with two *are* in the dictionary, but point at a word that isn't there, `decir combined with indirect object me and direct object lo`. Reading only the verb from that fixes `dímelo`, `díselo` and `contártelo`. The rule for two pronouns is still there, for the ones that aren't listed, like `tráemelo` and `explícamelo`.
- **Spellings are followed to the end:** `cacahuates` points at `cacahuate`, which points at `cacahuete`.
- **The wrong entry came first here too,** as in Chinese. `es` gave the plural of the letter *e*, `de` and `a` a letter's name, and `han` an old spelling of `hacer`. Letters' names and obsolete words now go last, and a verb's form only leads to verbs.
- **Capitals:** a word in small letters comes before the same one as a name, since the first word of a sentence is the more common case. So `Rosa` gives the flower, then the name.
- **Abbreviations** are found without their dot, which a selection loses: `Sr` finds `Sr.`
- **Furigana:** a short line of small letters, like `es`, over a taller one was dropped as furigana. Spanish has none, and no columns, so neither is looked for.
- **Not found:** `km` and `pH`, which the dictionary hasn't got. Of the 4,202 different words in 1,316 FLEURS sentences, 262 weren't found: names, foreign words, typos and those.
- `son` and `era` still give the noun before the form of `ser`. Both are real words, so this needs to know how common each is.

**English in the search bar,** for the languages that don't have jisho.org for it
- **`hello` lists `hola`:** a word typed in the search bar is also looked for among the English meanings. A selection in a capture never is, since it's Spanish.
- **The list is in the dictionary file,** made with it: 101,533 English phrases of up to 4 words, each with its Spanish words already in order. The file went from 28.3 to 29.6 MB, and importing it takes 23 MB more memory and no noticeable time. Kodama's versions from before still open such a file, and this one opens theirs, but has to download the dictionary again to find English in it.
- **Only a whole meaning counts,** e.g. `live` for "to live; to be alive". Every word inside the longer ones would be mostly noise.
- **The order is a guess,** since wty doesn't say how common a word is. `english_index.cpp` lists what it goes by. Its weights were picked on 134 everyday English words. Of 86 others, written down after that, an expected word came first for 63, and in the first three for 81. Still wrong: `write` gives `poner` first, and `beer` slang, `fría`.
- **With the frequency list the order is better:** 74 of the same 86 come first and 83 in the first three. The dictionary file keeps where in its entry each meaning is, so the list works whichever of the two is downloaded first.
- **Spanish comes first:** 43 of 218 everyday English words tried are also listed as Spanish, some of them far-fetched: `time` gives `timar`, `bread` gives `brear`. So the words that mean it come below, at most 5, under a line that says so. When there's no Spanish one, up to 10 are listed.

**A frequency list for Spanish**
- **[doozan's](https://github.com/doozan/spanish_data),** from film and TV subtitles: 24,750 words by their dictionary form, so `es`, `fue` and `era` all count as `ser`. A word's rank is its place in the list, the first one if it's there as a noun and as a verb. It's downloaded on a switch to Spanish, since its licence is open; the Japanese one only when asked for.
- **Every row is kept.** The ones without a part of speech (`NOUSAGE`) are mostly names and English words the dictionary doesn't have, but also `a`, the 6th.
- **Its flaws:** `ella` is second, since every `la` and `las` counts as it, and `sin embargo` isn't in it. For ordering, an expression it doesn't have counts as the 10,000th word, a word as the 60,000th.
- **It's made again every month,** so the app fetches one month's, by its commit, and checks its SHA-1.

**Not tried:** a real show, a real screenshot of one, Windows, and Anki itself (a stand-in for AnkiConnect was used).

## Licences
- **CC-CEDICT:** CC BY-SA 4.0, as the file itself says. The pages that say 3.0, like the Yomitan build's, look out of date.
- **wty:** CC BY-SA 4.0.
- **KRDICT:** [its own policy](https://krdict.korean.go.kr/eng/kboardPolicy/copyRightTermsInfo) says Creative Commons Attribution – Share Alike, commercial use included, without saying which version. Sounds and pictures have terms of their own.
- **The Korean OCR model:** Apache 2.0.

## Still to check
- **Real shows.** Both the clips and the pictures here were easier than what people will use Kodama on. About 20 lines from a show per language, scored as in [transcription-tests.md](transcription-tests.md), and a few real screenshots.
- **KRDICT against wty,** for the Korean nouns that weren't found.
- **The fonts to use,** and how big they are to download.
