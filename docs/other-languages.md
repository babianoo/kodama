# Other languages: what was found, and the plan (2026-12-22)

How to get Kodama to teach more than Japanese, with **Chinese, Korean and Spanish** first. This is about the language being *learnt*: definitions and the interface stay in English.

Nothing here is built yet.

## Short answer
- **Order: shared groundwork, then Chinese, Spanish, Korean.** Each one reuses what the last one built. Chinese needs the least, Korean the most.
- **Speech needs almost nothing.** Every whisper model the app offers is multilingual.
- **The dictionary importer already reads other languages' files.** Lookup and meanings need work after that.
- **Screen reading covers Chinese and Spanish, but not Korean,** which needs a second recognition model.
- **The font is the first thing a user would see break.** It has no Hangul, and lacks characters as common as 你 and 这.

## How it was checked
- **Kodama's own code** (`src/core/`) was compiled into a small test program and given Spanish, Korean and Chinese text.
- **Dictionaries:** the sample output that comes with [wty](https://crates.io/crates/wty) 0.8.2 (Wiktionary in Yomitan's format) was imported with `import_dictionary()`. The samples are tiny: 133 rows for Spanish, 79 for Korean, 3 for Chinese. The other lookups used short word lists written by hand.
- **OCR:** the character list was read out of PP-OCRv6 small as [RapidOCR](https://pypi.org/project/rapidocr/) 3.10.1 packages it. That's the same model as the app's, but not the same file: its SHA-1 differs from the one in `ocr_models.h`. No pictures were read.
- **Font:** the characters in `IBMPlexSansJP-Regular.ttf` were counted.

What's marked *from the code* below was read, not run.

## What works already
- **Speech.** `"ja"` is only passed in three places: `audio_pane.cpp`, `stash_transcriber.cpp` and `main_window.cpp`. How accurate whisper is in the other languages wasn't tested.
- **Importing.** All three sample dictionaries were read unchanged.
- **Inflected forms the dictionary lists.** wty writes them as rows that point at the dictionary form, which is what Jitendex does for other spellings, so the importer takes them as redirects:
  - `vivieron`, `vivía`, `viviendo` → `vivir`
  - `읽었어요`, `읽습니다` → `읽다`
- **Finding a word at the start of a selection.** `中国人都喜欢` finds `中国人`, and `학교에서` finds `학교`.
- **OCR for Chinese and Spanish.** All but 1 of the 3,666 common simplified characters checked are in the model's list, and every Spanish letter. `¡` isn't.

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

### Lookup, with only dictionary forms in the list
This is what happens to a form the dictionary doesn't list.

| Selected | Wanted | Found |
|---|---|---|
| `Hola` | `hola` | Nothing: capitals count |
| `comamos` | `comer` | Nothing |
| `dámelo` | `dar` | Nothing |
| `canciones` | `canción` | `can` |
| `desayuno` | Nothing, as it wasn't in the list | `des` |
| `갔어요` | `가다` | Nothing |
| `들었어` | `듣다` | Nothing |
| `먹었어요` | `먹다` | `먹` |
| `예뻐요` | `예쁘다` | `예` |

Trying ever less of the text is right for Japanese, Chinese and Korean particles. In Spanish it cuts words in half.

## The plan

### 1. Groundwork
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
- A Chinese font, checked for pinyin's tone marks too.
- A choice of simplified or traditional, which whisper is nudged towards with its prompt.
- No "Same reading" list: too many Chinese words share a reading for it to help.
- Subtitles in GB18030 and Big5.

*Done when:* a line from a show can be captured, looked up and made into a card, with no missing characters.

### 3. Spanish
- Dictionary: wty's Spanish–English one, with `plain_senses()` reading its meanings.
- Lookup tries whole words only, and ignores capitals. `¿` and `¡` are taken off with the other punctuation.
- `join_lines()` and `match_subtitles()` put a space between lines, and `tidy_line()` keeps short words.
- `make_transcript()` treats accented letters as letters.
- Rules for pronouns on the end of a verb, like `dámelo`.
- Subtitles in Windows-1252.

*Done when:* everything Spanish in the tables above comes out right, each with a test.

### 4. Korean
- Dictionary: wty's Korean–English one. [KRDICT](https://github.com/Samuihasu/krdict-yomichan) is written for learners and may be better, once its licence is confirmed.
- A Korean font.
- PaddleOCR's Korean recognition model, PP-OCRv5 mobile. It's for reading only: finding the lines stays with the model there is. `TextReader` then has to change models with the language.
- A Korean `deinflect()` for endings the dictionary doesn't list. It has to take syllables apart into letters: 갔 is 가 + ㅆ.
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
Searching by pinyin, colours for tones, frequency lists, word audio, Cantonese, and an interface in other languages.

## Still to check
- **Chinese:** the real CC-CEDICT file wasn't imported.
- **Spanish:** how much memory the full dictionary takes. Every word and row is kept in memory, at 40 bytes a row before the text, and Spanish verbs have a great many forms.
- **Korean:** the OCR model on real screenshots.
- **All three:** about 20 real clips each through whisper, scored as in [transcription-tests.md](transcription-tests.md).
- **Licences:**
  - wty's release script marks its dictionaries CC BY-SA 4.0.
  - The CC-CEDICT build says CC BY-SA 3.0, while Wikipedia says 4.0. The file itself should settle it.
  - KRDICT's own terms couldn't be read. The Yomitan build only says "Attribution - Share Alike", with no version.
