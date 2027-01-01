#include "ui/info_window.h"

#include <algorithm>
#include <format>
#include <iterator>
#include <string>
#include <string_view>
#include <vector>

// FLTK
#include <FL/Fl_Button.H>
#include <FL/Fl_Group.H>

#include "core/dictionary_files.h"
#include "core/settings.h"
#include "core/translator.h"
#include "ui/category_button.h"
#include "ui/settings_store.h"
#include "ui/smooth_scroll.h"
#include "ui/theme.h"
#include "ui/window_place.h"
#include "ui/wrapped_text.h"

// In sidebar order, from the first steps to what helps once it's all
// known
static constexpr const char* TOPIC_NAMES[] = {"Getting started", "Capturing a line", "Reading the screen",
                                              "Making cards",    "The stash",        "Searching",
                                              "Shortcuts",       "Tips",             "Other languages"};
// Indexes into TOPIC_NAMES
enum Topic : size_t { GETTING_STARTED, CAPTURING, READING_SCREEN, CARDS, STASH, SEARCHING, SHORTCUTS, TIPS, OTHER_LANGUAGES };

// Laid out like the settings window's sidebar, a little wider for "Reading
// the screen"
static constexpr int SIDEBAR_W = 170;
static constexpr int TOPIC_H = 36;
static constexpr int MARGIN = 20;
static constexpr int TOP = 4;

static const TextStyle HEADING{FL_HELVETICA_BOLD, 15};
static const TextStyle BODY{FL_HELVETICA, 14};
static const TextStyle KEY{FL_HELVETICA_BOLD, 14};
static const TextStyle NOTE{FL_HELVETICA, 13, DIM};

namespace {

// A topic's text, built a piece at a time. In what's given, a key's name
// goes in [brackets]: it's shown bold, without them.
class Page {
public:
    std::vector<TextSpan> spans;

    // Over what follows it
    Page& heading(std::string_view text){
        spans.push_back({std::string(text) + '\n', HEADING});
        return *this;
    }
    // Then an empty line
    Page& para(std::string_view text){
        marked(text);
        spans.push_back({"\n\n", BODY});
        return *this;
    }
    // Wrapped lines line up after the bullet. end_list() after the last.
    Page& bullet(std::string_view text){
        spans.push_back({"• ", BODY});
        marked(text);
        spans.push_back({"\n", BODY});
        return *this;
    }
    // The same, numbered
    Page& step(int n, std::string_view text){
        spans.push_back({std::format("{}. ", n), BODY});
        marked(text);
        spans.push_back({"\n", BODY});
        return *this;
    }
    // An empty line after the last bullet or step
    Page& end_list(){
        spans.push_back({"\n", BODY});
        return *this;
    }
    // Small and grey, then an empty line
    Page& note(std::string_view text){
        spans.push_back({std::string(text) + "\n\n", NOTE});
        return *this;
    }

private:
    void marked(std::string_view text){
        while (!text.empty()){
            const size_t open = text.find('[');
            const size_t close = open == std::string_view::npos ? open : text.find(']', open + 1);
            if (close == std::string_view::npos){
                spans.push_back({std::string(text), BODY});
                return;
            }
            if (open > 0) spans.push_back({std::string(text.substr(0, open)), BODY});
            spans.push_back({std::string(text.substr(open + 1, close - open - 1)), KEY});
            text.remove_prefix(close + 1);
        }
    }
};

// How the text names the two shortcuts that work in any app: the keys
// set, as [keys], or, without one, or on Linux where the desktop owns
// them, in words
struct Keys {
    std::string capture, stash;
    // On the controller, as [buttons], or empty for none. Windows only.
    std::string pad_capture, pad_stash;
    // Whether each has a key the app knows
    bool capture_set = false, stash_set = false;
};

Keys keys_of(const Settings& s){
    Keys k;
#ifdef _WIN32
    k.capture_set = !s.buffer.shortcut.empty();
    k.stash_set = !s.buffer.stash_shortcut.empty();
    k.capture = k.capture_set ? std::format("[{}]", s.buffer.shortcut) : "the capture shortcut";
    k.stash = k.stash_set ? std::format("[{}]", s.buffer.stash_shortcut) : "the stash shortcut";
    if (!s.controller.capture.empty()) k.pad_capture = std::format("[{}]", s.controller.capture);
    if (!s.controller.stash.empty()) k.pad_stash = std::format("[{}]", s.controller.stash);
#else
    (void)s;
    k.capture = "your capture key";
    k.stash = "your stash key";
#endif
    return k;
}

Page getting_started(const Settings& s, const Keys& k){
    Page p;
    p.para(std::format("Kodama keeps the last {} seconds of whatever your computer plays: anime, a YouTube video, a "
                       "stream, a game. When you miss a line, press {}, and it opens, ready to turn into text, look "
                       "up and add to Anki.", s.buffer.seconds, k.capture));
    if (!s.buffer.enabled)
        p.note("Recording is off now, so a capture only has the screen. Turn it on in Settings > Recording.");

    p.heading("Before your first capture");
    p.step(1, "Download a whisper model in Settings > Speech-to-Text, and choose it. Start with the one marked "
              "Recommended, which depends on your graphics card. small is faster, but gets harder words wrong more "
              "often than large-v3-turbo-q5_0.");
    p.step(2, "For cards, open Anki with the AnkiConnect add-on, and choose a deck in Settings > Anki.");
    p.step(3, "MyMemory translates whole lines without a key. For better translations, put a DeepL API key in "
              "Settings > General, and choose DeepL there. A free one works.");
    p.end_list();

    p.heading("Then");
#ifdef _WIN32
    if (k.capture_set)
        p.para(std::format("Play something, and leave Kodama open in the background. {} works in any app, even "
                           "fullscreen.", k.capture));
    else
        p.para("Set a capture shortcut in Settings > Shortcuts. Then play something, and leave Kodama open in the "
               "background: the shortcut works in any app, even fullscreen.");
#else
    p.para("Bind a key to Kodama's capture command in your desktop's settings: Settings > Shortcuts shows the "
           "command. Then play something, and leave Kodama open in the background.");
#endif
    p.para("The dot at the bottom left of the main window is red while Kodama is listening.");
    p.note("Hover over a setting to see what it does.");
    return p;
}

Page capturing(const Settings& s, const Keys& k){
    Page p;
    p.para(std::format("Press {} right after the line. The capture window opens with the last {} seconds "
                       "selected on the waveform.", k.capture, s.buffer.selection_seconds));
    p.bullet("Drag on the waveform to select the line. [Space] plays the selection, and stops it.");
    p.bullet("[Enter] turns the selection into text. [Esc] cancels while it's working.");
    p.bullet("Words whisper wasn't sure it heard right are tinted gold. Listen for those before trusting them.");
    p.bullet("Double-click a word in the text, or drag over it, to look it up. Inflected words are found too: 悩んでた "
             "finds 悩む.");
    p.bullet("What's been transcribed stays gold on the waveform, also in the next capture while it's still in the "
             "buffer. Click it to get its text back without transcribing it again, or to delete it with [Del]. What "
             "you drag snaps to its edges; hold [Ctrl] to stop that. A line inside a longer one is a deeper gold, "
             "with its own text.");
    p.bullet("Select part of what's gold to get only what's said in that part. If a word is missing at an edge, drag "
             "the edge a little, or press [Enter] to transcribe the part on its own.");
    const char* const translator = API_NAMES[static_cast<size_t>(s.api.line_translator)];
    p.bullet(translates_by_itself(s)
                 ? std::format("The line is translated by {} as soon as it's there. Untick Translate automatically in "
                               "Settings > General to only translate with Translate, or [Ctrl+T].", translator)
                 : std::format("Translate, or [Ctrl+T], translates the whole line with {}. Settings > General can do "
                               "it as soon as it's there.", translator));
    p.bullet("Stash, at the top right, or [Ctrl+S], keeps the line in the stash for later, with its text and "
             "translation.");
    p.bullet("[Esc] closes the window when nothing is running.");
    p.end_list();

    p.heading("With subtitles");
    p.para("If you have the episode's Japanese subtitles, an .srt or .ass file, press Subtitles... to import them. "
           "When a transcript is close to one of their lines, that line is shown instead, since the subtitles have "
           "it right; Use Whisper's goes back to what whisper heard. Click a line on the subtitles to use it as the "
           "text. They stay for the next captures until you press Remove.");
    return p;
}

Page reading_screen(const Settings& s, const Keys& k){
    Page p;
    p.para("For games and visual novels. The capture window has two sides: Audio, what was heard, and Screen, what "
           "was on the screen. [F2] switches, and the next capture opens on the side you used last. A dot on the "
           "other side's button means it has text too.");
    p.bullet(std::format("Screen shows the screenshot taken when you pressed {}, and reads the text on it. The "
                         "first time, the models that read it are downloaded, about 30 MB.", k.capture));
    p.bullet("Drag a rectangle around the text box to read only that. It's kept for the game, so the next capture "
             "there reads only it too. Whole screen reads all of it again. Hold [Shift] while you drag to keep the "
             "rectangle's shape.");
    if (s.buffer.enabled && s.buffer.screenshots)
        p.bullet(std::format("If the line is already gone, click an earlier screenshot in the row under it. One is "
                             "kept every {} seconds.", s.buffer.screenshot_seconds));
    p.bullet("[Enter] reads it again. [Space] plays the audio selected on the Audio side, e.g. the line's voice.");
    p.bullet("Look words up and translate as on the Audio side.");
    p.end_list();
    return p;
}

Page cards(const Settings& s){
    Page p;
    p.para("Cards go to Anki through the AnkiConnect add-on, so Anki has to be open.");
    p.step(1, "Select a word in the text. The card gets the first dictionary entry; to use another, click the "
              "circle before it.");
    p.step(2, "Press Add to Anki, or [Ctrl+N].");
    p.step(3, "Check the fields. Highlight is the part of the sentence shown bigger and in color.");
    p.step(4, "Drag on the picture to crop it to the video. The crop is kept for the next card. Hold [Shift] to "
              "keep its shape.");
    p.step(5, "Press Add card, or [Ctrl+Enter].");
    p.end_list();

    p.heading("What a card gets");
    p.bullet("Audio: the line selected on the waveform. [Space] plays it when you aren't typing in a field. Untick "
             "On the card to leave it off.");
    if (s.buffer.screenshots)
        p.bullet("Picture: the screenshot nearest the middle of the selection, or for text on the screen, the one "
                 "it was read from. Click another in the row under it to use that one.");
    else
        p.bullet("Picture: the screenshot taken when you pressed the shortcut.");
    p.bullet(s.anki.word_audio_jpod101 || !s.anki.word_audio_url.empty()
                 ? "Word audio, the word said on its own, from where Settings > Anki says."
                 : "Word audio, the word said on its own: none until you choose where it comes from, in "
                   "Settings > Anki.");
    if (s.general.language == Language::Japanese)
        p.bullet("How a word like 癖 is often read in compounds, when it's looked up in one. Compounds, on the card "
                 "window, leaves it off.");
    p.bullet("Cards are tagged kodama, to find them in Anki.");
    p.end_list();
    p.note("Kodama's own note type is added to Anki with your first card: the sentence on the front, the word, its "
           "meaning, the audio and the picture on the back. Settings > Anki can use another.");
    return p;
}

Page stash(const Settings& s, const Keys& k){
    Page p;
    p.para(std::format("When you'd rather not stop the show, press {} instead of {}. Nothing opens: the line is "
                       "kept, with its screenshots, to look at later.", k.stash, k.capture));
    if (!s.buffer.enabled)
        p.note("Recording is off now, so there's nothing to stash. Turn it on in Settings > Recording.");
    if (s.buffer.stash_chime)
        p.para("A rising chime says it was kept, a low one that it wasn't. The stash window then says why.");
    p.bullet("The stash button, the tray at the top right of the main window, shows how many lines are waiting.");
    p.bullet("Double-click a line, or press [Enter], to open it in the capture window, then go on as with a capture. "
             "Making a card from it takes it out of the stash, unless Keep it stashed at the top right is ticked. "
             "Settings > General can tick it for every line.");
    p.bullet("What you transcribe or translate in it is saved with it, for the next time you open it.");
    p.bullet("[Delete] removes one, Clear All all of them.");
    p.end_list();
    p.para(s.buffer.stash_transcribe
               ? "Each line is turned into text as soon as it's stashed, so the stash shows what it says. Untick "
                 "Transcribe stashed lines right away in Settings > Recording if that slows down a game."
               : "Tick Transcribe stashed lines right away in Settings > Recording to see what each line says in "
                 "the stash. It's off at first: whisper then runs while you watch, which can slow down a game.");
    p.note("Stashed lines are saved on this computer until you make a card from them (without Keep it stashed) "
           "or delete them: about 3 MB "
           "for 30 seconds, and as much again for the screenshots.");
    return p;
}

Page searching(){
    Page p;
    p.para("The main window is a dictionary too. Type or paste Japanese in the search bar, and press [Enter]. "
           "[Shift+Enter] starts a new line.");
    p.bullet("The + at the bar's left picks how to search. Jisho looks words up in the dictionary that comes with "
             "Kodama, and on jisho.org when it has nothing, e.g. for English.");
    p.bullet("DeepL translates the whole text, with your key from Settings > General.");
    p.bullet("MyMemory translates Japanese text without a key, but less well, and only so much a day.");
    p.bullet("Record Input, also under +, records you through the microphone and puts what you said in the bar. "
             "Click the red button to stop. Check the text before searching: whisper can get words wrong.");
    p.end_list();

    p.heading("History");
    p.para("The clock button at the top right keeps what you searched. Double-click a search, or press [Enter], to "
           "make it again, and [Delete] removes it. A DeepL translation is kept with its search, so making it "
           "again doesn't use up your key's quota.");
    return p;
}

Page shortcuts(const Keys& k){
    Page p;
    p.heading("In any app");
#ifdef _WIN32
    p.bullet(k.capture_set ? std::format("{} captures what was just played and what's on the screen.", k.capture)
                           : std::string("No capture shortcut is set."));
    p.bullet(k.stash_set ? std::format("{} stashes it for later.", k.stash)
                         : std::string("No stash shortcut is set."));
    if (!k.pad_capture.empty()) p.bullet(std::format("{} on the controller captures.", k.pad_capture));
    if (!k.pad_stash.empty()) p.bullet(std::format("{} on the controller stashes.", k.pad_stash));
    p.end_list();
    p.para(k.pad_capture.empty() && k.pad_stash.empty()
               ? "Change them in Settings > Shortcuts. A game controller can do them too: buttons held together, "
                 "e.g. Back+A, set there under Controller."
               : "Change them in Settings > Shortcuts.");
#else
    (void)k;
    p.para("Wayland lets no app take a key for itself, so bind keys in your desktop's settings to Kodama's capture "
           "and stash commands. Settings > Shortcuts shows them, with the right path.");
#endif

    p.heading("Capture window");
    p.bullet("[F2] switches between Audio and Screen.");
    p.bullet("[Space] plays the selected audio, and stops it.");
    p.bullet("[Enter] turns the selection into text, or on Screen reads it again.");
    p.bullet("[Esc] cancels turning it into text or reading it, or else closes the window.");
    p.bullet("[Ctrl+T] translates the whole line.");
    p.bullet("[Ctrl+N] makes a card.");
    p.bullet("[Del] deletes the text of the selected line, if it's been transcribed.");
    p.bullet("[Ctrl+S] stashes the line, to look at later.");
    p.end_list();

    p.heading("Card window");
    p.bullet("[Ctrl+Enter] adds the card.");
    p.bullet("[Space] plays its audio when you aren't typing in a field.");
    p.bullet("[Esc] closes it without adding.");
    p.end_list();

    p.heading("Main window, History and the stash");
    p.bullet("[Enter] searches. [Shift+Enter] starts a new line in the search bar.");
    p.bullet("In History and the stash, [Up] and [Down] move, [Enter] opens and [Delete] removes.");
    p.end_list();

    p.heading("Any text");
    p.para("Drag over text to select it. [Ctrl+C] copies it, [Ctrl+A] selects all of it, and right-clicking opens "
           "a menu with both.");
    return p;
}

Page tips(){
    Page p;
    p.bullet("Press the shortcut just after the line ends: the end of what was kept is what starts selected.");
    p.bullet("Don't want to pause? Stash lines while you watch, and make the cards afterwards.");
    p.bullet("Watching with Japanese subtitles? Import them once, and every transcript is checked against them.");
    p.bullet("A visual novel with voices: read the line on Screen, then switch to Audio and select its voice, so "
             "the card gets both.");
    p.bullet("Kanji coming out wrong? A larger whisper model, like large-v3-turbo-q5_0, gets them right more often.");
    p.bullet("A game needs all its video memory? Untick Transcribe on the GPU in Settings > Speech-to-Text.");
    p.bullet(std::format("The dictionary keeps itself current: once it's over {} days old, Kodama offers a newer "
                         "one. Settings > Sources looks on demand.", DICTIONARY_MAX_AGE_DAYS));
    p.bullet("Dark mode is in Settings > General.");
    p.end_list();

    p.heading("What stays on your computer");
    p.para("The last seconds of audio and the screenshots are only kept in memory, unless you stash a line or make "
           "a card. Turning speech into text and reading the screen run on your computer. What leaves it: words "
           "looked up on jisho.org, text sent to DeepL or MyMemory (with your email address, if you gave MyMemory one), word audio once you turn it on, and the cards "
           "you add to your own Anki. And at each start, Kodama asks GitHub whether a newer version is out, sending nothing "
           "but the request; Settings > Sources turns that off.");
    return p;
}

Page other_languages(const Settings& s){
    Page p;
    p.para("Kodama was made for Japanese, and can now be used to learn Spanish too. That part is experimental: "
           "expect rough edges, and please say what's wrong or missing.");
    if (s.general.language != Language::Japanese)
        p.note(std::format("Kodama is set to {} now. The rest of this help is written for Japanese, but works the same.",
                           language_info(s.general.language).name));

    p.heading("Switching");
    p.bullet("Settings > General switches the language. Switch before you capture: a capture is transcribed, looked "
             "up and translated in the language it was taken in, and a stashed line in the one it was stashed in.");
    p.bullet("Each language has its own deck, note type and fields. Pick it, then choose a deck in Settings > Anki.");
    p.bullet("Making a search from another language again, from History, switches to it.");
    p.end_list();

    p.heading("Spanish");
    p.bullet(std::format("The dictionary is Wiktionary's, about {} MB. It's downloaded when you first pick Spanish; the main "
                         "window shows how far it is at the bottom left.", language_info(Language::Spanish).dictionary_mb));
    p.bullet("Select whole words. Capitals don't matter, and verb forms are found: vivieron finds vivir, and dímelo "
             "finds decir. Expressions like sin embargo work too.");
    p.bullet("The search bar takes English too: hello lists hola and other words that mean it. For a word that's also "
             "Spanish, like red, the Spanish one comes first and those that mean it, like rojo, below.");
    p.bullet("Settings > Sources can download a list of how common words are in film and TV subtitles. Each word then "
             "shows its rank, and the words found by an English one come in a better order.");
    p.bullet("There's no reading, pitch accent or word audio, and jisho.org isn't asked.");
    p.bullet("Reading the screen misses the ¡ at the start of a sentence.");
    p.end_list();
    p.note("For subtitles, import a Spanish .srt or .ass file. Older ones in Windows-1252 work too.");
    return p;
}

}    // namespace

InfoWindow::InfoWindow(SettingsStore& settings) : settings(settings){
    // win is the current group here, like in MainWindow

    // Its own group so the topics only deselect each other
    Fl_Group* sidebar = new Fl_Group(0, 0, SIDEBAR_W, win.h());
    sidebar->box(FL_FLAT_BOX);
    sidebar->color(sidebar_color());
    for (size_t i = 0; i < std::size(TOPIC_NAMES); ++i){
        Fl_Button* topic = new CategoryButton(0, TOP + static_cast<int>(i) * TOPIC_H, SIDEBAR_W, TOPIC_H,
                                              TOPIC_NAMES[i], MARGIN);
        topic->callback(on_topic, this);
        topics.push_back(topic);
    }
    sidebar->end();

    // Right of the sidebar, down to the bottom. Its scrollbar is at the
    // window's edge, not in the middle of the page.
    const int left = SIDEBAR_W + MARGIN;
    scroll = new SmoothScroll(left, TOP, win.w() - left, win.h() - TOP);
    scroll->box(FL_FLAT_BOX);
    scroll->color(FL_BACKGROUND_COLOR);
    text = new WrappedText(left, TOP, scroll->content_w());
    text->color(FL_BACKGROUND_COLOR);
    // As far from the scrollbar as from the sidebar
    text->right_margin(MARGIN);
    scroll->end();

    topics[0]->setonly();

    // No resizable() on purpose: FLTK then keeps the window at a fixed size.
    win.end();
    win.add_title_bar();
    remember_place(win, settings, &WindowPlaces::info);

    // The shortcuts and seconds it says can change while it's open
    settings_listener = settings.add_listener([this]{ refresh(); });
}

InfoWindow::~InfoWindow(){
    settings.remove_listener(settings_listener);
}

void InfoWindow::show(){
    win.show();
    // Once the window is there: its text can only be laid out then
    refresh();
}

void InfoWindow::on_topic(Fl_Widget* w, void* data){
    InfoWindow* self = static_cast<InfoWindow*>(data);
    const auto it = std::ranges::find(self->topics, w);
    self->select(static_cast<size_t>(it - self->topics.begin()));
}

void InfoWindow::select(size_t i){
    selected = i;
    topics[i]->setonly();
    refresh();
}

void InfoWindow::refresh(){
    if (!win.shown()) return;
    const Settings& s = settings.get();
    const Keys k = keys_of(s);
    const BufferSettings& b = s.buffer;
    // Everything the text says that can change
    const std::string key = std::format("{}|{}|{}|{}|{}|{}|{}|{}|{}|{}|{}|{}|{}|{}|{}", selected, k.capture, k.stash,
                                        k.pad_capture, k.pad_stash, b.enabled, b.seconds, b.selection_seconds,
                                        b.screenshots, b.screenshot_seconds, b.stash_chime, b.stash_transcribe,
                                        std::format("{}{}", static_cast<int>(s.api.line_translator),
                                                    translates_by_itself(s)), language_info(s.general.language).id,
                                        s.anki.word_audio_jpod101 || !s.anki.word_audio_url.empty());
    if (key == shown_for) return;
    shown_for = key;

    Page page;
    switch (static_cast<Topic>(selected)){
    case GETTING_STARTED: page = getting_started(s, k); break;
    case CAPTURING: page = capturing(s, k); break;
    case READING_SCREEN: page = reading_screen(s, k); break;
    case CARDS: page = cards(s); break;
    case STASH: page = stash(s, k); break;
    case SEARCHING: page = searching(); break;
    case SHORTCUTS: page = shortcuts(k); break;
    case TIPS: page = tips(); break;
    case OTHER_LANGUAGES: page = other_languages(s); break;
    }
    scroll->scroll_to_top();
    text->text(page.spans);
    scroll->redraw();
}
