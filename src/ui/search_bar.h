#pragma once

#include <functional>
#include <string>

// FLTK
#include <FL/Fl_Group.H>

#include "core/api.h"

// Only pointers to these are stored here, so the full headers are
// included in search_bar.cpp instead.
class Fl_Box;
class Fl_Button;
class Fl_Widget;
// The text box. Defined in search_bar.cpp, since only SearchBar uses it.
class SearchInput;

// What the "+" button shows about recording speech, which the window sets
enum class RecordState { Idle, Recording, Transcribing };

// Google-style pill search bar: "+" menu in the left end, text box in the
// middle, Search button in the right end. The menu has Record Input and
// the APIs. While recording, the "+" button is a red mic that stops it. It's PILL_H tall while the
// text fits on one line. Longer text wraps, and the bar grows down with
// it, up to MAX_LINES lines; past that the text box scrolls.
//
// It holds up to MAX_CHARS characters. Text that would go past that is
// cut there, however it comes in: typed, pasted, dropped or said. Close
// to it, from COUNTER_FROM, a count like "4,523 / 5,000" shows under the
// text, red once it's full, and the bar grows a little to make room.
//
// Clicking Search or pressing Enter calls the bar's own callback(), so a
// window sets it like for any other widget. Shift+Enter adds a new line.
class SearchBar : public Fl_Group {
public:
    static constexpr int MAX_LINES = 5;
    // Characters, not bytes: a Japanese one takes 3 bytes in UTF-8
    static constexpr int MAX_CHARS = 5000;
    // 90% of it
    static constexpr int COUNTER_FROM = MAX_CHARS * 9 / 10;

    SearchBar(int x, int y, int w);
    // Cancels a cut that's still waiting, see limit_text()
    ~SearchBar() override;

    std::string text() const;
    Api api() const { return current_api; }
    // Picks api in the "+" menu, e.g. to search again with the API used
    // before. Doesn't call the on_api_change listener.
    void set_api(Api api);
    // The language being learnt, which the menu names its dictionary by
    void set_language(Language language);
    // listener is called after the user picks another API in the "+" menu,
    // e.g. to remember it
    void on_api_change(std::function<void()> listener){ api_listener = std::move(listener); }

    // Shrinks the bar to the text's first line, e.g. once a search starts,
    // so the results get the space. Clicking or editing the text shows all
    // of it again.
    void collapse();

    // listener is called after the bar's height changes, so the window can
    // move what's under it
    void on_height_change(std::function<void()> listener){ height_listener = std::move(listener); }

    // listener is called with true when the mouse moves onto the text box,
    // and false when it leaves, e.g. to hide another scrollbar meanwhile
    void on_input_hover(std::function<void(bool hovered)> listener);

    // listener is called when the user picks Record Input, or clicks the
    // "+" button while Recording to stop. The window does it, then sets
    // the state to match.
    void on_record(std::function<void()> listener){ record_listener = std::move(listener); }
    void record_state(RecordState state);
    RecordState record_state() const { return current_record_state; }
    // How long it's been recording, shown in the "+" button's tooltip
    void record_time(int seconds);
    // Puts text in the text box, replacing what's there, with the cursor
    // at its end, e.g. what was said
    void set_text(const std::string& text);

    // Keeps the API button its size, centered, and stretches the text box
    // and Search button to the bar's height. Fl_Group's own resize() would
    // stretch the API button too.
    void resize(int x, int y, int w, int h) override;
    int handle(int event) override;

protected:
    void draw() override;

private:
    // Created with new in the constructor and added to this group, which
    // deletes them when it dies. SearchBar only keeps a handle to them.
    SearchInput* input = nullptr;
    Fl_Button* search_btn = nullptr;
    Fl_Button* api_btn = nullptr;
    Fl_Box* divider = nullptr;
    // How many characters there are, under the text. Hidden until
    // COUNTER_FROM.
    Fl_Box* counter = nullptr;

    Api current_api = Api::Jisho;
    Language language = Language::Japanese;
    RecordState current_record_state = RecordState::Idle;
    std::function<void()> record_listener;
    std::function<void()> api_listener;

    // Height of a line of text. 0 until the bar is shown, since measuring
    // the font needs the display.
    int line_h = 0;
    // How many lines of text the bar is tall enough for
    int shown_lines = 1;
    bool collapsed = false;

    std::function<void()> height_listener;

    // Space above and below the text box, so its first line is centered
    // on the buttons
    int text_pad() const;
    int height_for(int lines) const;
    void place_children();
    // Grows or shrinks the bar to fit the text, or one line when collapsed
    void fit_text();
    // Characters in the text box. Counted, since its buffer has bytes.
    int count_chars() const;
    // Shows or hides the counter, and updates it. Call fit_text() after,
    // which makes room for it.
    void update_counter();
    // Where the newest text was inserted, while it waits to be cut
    int cut_start = 0, cut_end = 0;
    // If the text is over MAX_CHARS, cuts the end off what was inserted
    // from cut_start to cut_end, as much as goes past it, and beeps
    void limit_text();
    // Makes the "+" button show current_record_state
    void show_record_state();

    // Static because FLTK callbacks are plain functions; the SearchBar
    // comes in through data.
    static void on_api_btn(Fl_Widget* w, void* data);
    static void on_submit(Fl_Widget* w, void* data);
    // Fl_Text_Buffer's modify callback
    static void on_text_modified(int pos, int inserted, int deleted, int restyled,
                                 const char* deleted_text, void* data);
    // Right after text is inserted, to cut what goes past MAX_CHARS
    static void on_limit_timeout(void* data);
};
