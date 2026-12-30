#include "ui/history_table.h"

#include <algorithm>
#include <cstdint>
#include <ctime>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

// FLTK
#include <FL/Fl.H>
#include <FL/fl_draw.H>
#include <FL/Fl_Input.H>
#include <FL/Fl_Menu_Item.H>

#include "core/api.h"
#include "core/local_time.h"
#include "ui/clipboard.h"
#include "ui/fit_line.h"
#include "ui/smooth_scroll.h"
#include "ui/theme.h"

static constexpr int HEADER_H = 26;
static constexpr int ROW_H = 26;
// Space between a column's edge and its text
static constexpr int PAD = 8;
// The right two columns; Search gets the rest
static constexpr int TIME_W = 130;
static constexpr int API_W = 90;
// The API's badge in front of a search
static constexpr int BADGE = 16;
static constexpr int BADGE_GAP = 6;

// Indexed by Api: the badge's color. Jisho in denim, DeepL in
// cognac, MyMemory in grey.
static const Fl_Color BADGE_COLORS[] = {DENIM, COGNAC, DIM};

// Left edges of the columns, for a table at x that's w wide
struct Columns {
    int search, time, api;
};

static Columns columns(int x, int w){
    return {.search = x, .time = x + w - API_W - TIME_W, .api = x + w - API_W};
}

// Shorter the more recent, to fit the Time/Date column:
//   today:          14:52
//   the last week:  Mon 14:52
//   this year:      Oct 5
//   before that:    2025-10-05
static std::string short_time(std::int64_t time, const std::tm& now){
    const std::tm t = local_time(time);
    const auto days_ago = (day_of(now) - day_of(t)).count();
    if (days_ago == 0) return format_time(t, "%H:%M");
    if (days_ago > 0 && days_ago < 7) return format_time(t, "%a %H:%M");
    // Not %e, which pads the day with a space
    if (t.tm_year == now.tm_year) return format_time(t, "%b ") + std::to_string(t.tm_mday);
    return format_time(t, "%Y-%m-%d");
}

// A circle in the color of entry's API, with the first letter of its name
static void draw_badge(const HistoryEntry& entry, int x, int y){
    const auto i = static_cast<size_t>(entry.api);
    const char letter[] = {api_name(entry.api, entry.language)[0], '\0'};
    fill_pill(x, y, BADGE, BADGE, BADGE_COLORS[i]);
    fl_font(FL_HELVETICA_BOLD, 11);
    fl_color(FL_WHITE);
    fl_draw(letter, x, y, BADGE, BADGE, FL_ALIGN_CENTER);
}

// The rows: one per entry, at least as tall as the scroll it's in, so the
// note shown without any can sit in its middle. Only draws the rows in
// view, so a long history costs no more than a short one.
class HistoryRows : public Fl_Widget {
public:
    HistoryRows(int x, int y, int w, int h) : Fl_Widget(x, y, w, h){
        // Draws its own background, since it can be redrawn without its
        // parent
        box(FL_FLAT_BOX);
        color(FL_BACKGROUND2_COLOR);
    }

    std::vector<const HistoryEntry*> entries;

    // The columns of text, which stop before the scrollbar the rows go on
    // under
    Columns text_columns() const {
        return columns(x(), w() - SmoothScroll::BAR_W);
    }

    // Shown when there are no entries
    const char* empty_note = "";
    // Indexes into entries, -1 for none
    int selected = -1;
    int hovered = -1;
    // The selected one's query, API and language, to find it again among new
    // entries: the old ones may already be gone
    std::optional<std::tuple<std::string, Api, Language>> selected_key;
    std::function<void()> select_listener;
    std::function<void(const std::string& query, Api api, Language language)> activate_listener;
    std::function<void(const std::string& query, Api api, Language language)> delete_listener;

    // Row at window y, or -1 if there's none there
    int row_at(int y) const {
        if (y < this->y()) return -1;
        const int row = (y - this->y()) / ROW_H;
        return row < static_cast<int>(entries.size()) ? row : -1;
    }

    // Clamped to the rows there are, and scrolled into view. Does nothing
    // without rows.
    void select(int row){
        if (entries.empty()) return;
        row = std::clamp(row, 0, static_cast<int>(entries.size()) - 1);
        // The scroll this is in
        static_cast<SmoothScroll*>(parent())->scroll_into_view(row * ROW_H, ROW_H);
        if (row == selected) return;
        selected = row;
        selected_key.emplace(entries[row]->query, entries[row]->api, entries[row]->language);
        redraw();
        if (select_listener) select_listener();
    }

    // Up, Down, Page Up, Page Down, Home and End move the selection,
    // Enter makes the selected search again and Delete deletes it. Returns
    // whether it took key.
    bool key(int key){
        if (entries.empty()) return false;
        // Rows that fit in the scroll, less one, so the page keeps one
        // row of the last in view
        const int page = std::max(1, parent()->h() / ROW_H - 1);
        // With none selected, any of them starts at the first row
        const int from = selected;
        switch (key){
        case FL_Up: select(from < 0 ? 0 : from - 1); return true;
        case FL_Down: select(from + 1); return true;
        case FL_Page_Up: select(from < 0 ? 0 : from - page); return true;
        case FL_Page_Down: select(from < 0 ? 0 : from + page); return true;
        case FL_Home: select(0); return true;
        case FL_End: select(static_cast<int>(entries.size()) - 1); return true;
        case FL_Enter:
        case FL_KP_Enter: return tell(activate_listener);
        case FL_Delete: return tell(delete_listener);
        }
        return false;
    }

    int handle(int event) override {
        switch (event){
        case FL_ENTER:
        case FL_MOVE:
            set_hovered(row_at(Fl::event_y()));
            return 1;    // 1 on FL_ENTER, or there are no FL_MOVEs
        case FL_LEAVE:
            set_hovered(-1);
            return 1;

        case FL_PUSH: {
            const int button = Fl::event_button();
            if (button != FL_LEFT_MOUSE && button != FL_RIGHT_MOUSE) break;
            take_focus();    // For the keys
            const int row = row_at(Fl::event_y());
            if (row < 0) return 1;
            // A double-click's second click is on the row its first one
            // selected
            const bool again = button == FL_LEFT_MOUSE && Fl::event_clicks() > 0 && row == selected;
            select(row);
            if (again) tell(activate_listener);
            else if (button == FL_RIGHT_MOUSE) show_menu();
            return 1;
        }

        case FL_FOCUS:
        case FL_UNFOCUS:
            return 1;    // Accepts keyboard focus
        case FL_KEYBOARD:
            if (Fl::event_state(FL_COMMAND) && Fl::event_key() == 'c') return copy();
            return key(Fl::event_key()) ? 1 : 0;
        }
        return Fl_Widget::handle(event);
    }

    void draw() override {
        draw_box();
        if (entries.empty()){
            fl_font(FL_HELVETICA_ITALIC, FL_NORMAL_SIZE);
            fl_color(DIM);
            fl_draw(empty_note, x(), y(), w(), h(), FL_ALIGN_CENTER);
            return;
        }

        // The part on screen. The rest is clipped away by the scroll.
        int clip_x, clip_y, clip_w, clip_h;
        fl_clip_box(x(), y(), w(), h(), clip_x, clip_y, clip_w, clip_h);
        const int first = std::max(0, (clip_y - y()) / ROW_H);
        const int last = std::min(static_cast<int>(entries.size()), (clip_y + clip_h - y()) / ROW_H + 1);

        const std::tm now = local_time(unix_now());
        for (int i = first; i < last; ++i) draw_row(i, now);
    }

private:
    // Calls listener with the selected search. Copied first: making it
    // again or deleting it changes the history, and with it entries.
    bool tell(const std::function<void(const std::string&, Api, Language)>& listener) const {
        if (selected < 0 || !listener) return false;
        const std::string query = entries[selected]->query;
        listener(query, entries[selected]->api, entries[selected]->language);
        return true;
    }

    // Copies the selected search, all of it, to the clipboard
    bool copy() const {
        if (selected < 0) return false;
        clipboard_copy(entries[selected]->query);
        return true;
    }

    // Search Again, Copy and Delete, for the selected search
    void show_menu(){
        // The last item stays empty: it ends the menu
        Fl_Menu_Item menu[4]{};
        menu[0].label("Search Again");
        menu[1].label(Fl_Input::copy_menu_text);    // Same label as text fields
        menu[1].flags = FL_MENU_DIVIDER;
        menu[2].label("Delete");

        fl_cursor(FL_CURSOR_DEFAULT);
        const Fl_Menu_Item* chosen = menu->popup(Fl::event_x(), Fl::event_y());
        if (chosen == &menu[0]) tell(activate_listener);
        else if (chosen == &menu[1]) copy();
        else if (chosen == &menu[2]) tell(delete_listener);
    }

    void set_hovered(int row){
        if (row == hovered) return;
        hovered = row;
        redraw();
    }

    void draw_row(int i, const std::tm& now) const {
        const HistoryEntry& entry = *entries[i];
        const int top = y() + i * ROW_H;
        // Computed here, not as constants: the colors can still change
        // (e.g. with -bg) before the first window is created
        if (i == selected)
            fl_draw_box(FL_FLAT_BOX, x(), top, w(), ROW_H, PICKED_TINT);
        else if (i == hovered)
            fl_draw_box(FL_FLAT_BOX, x(), top, w(), ROW_H, fl_color_average(FL_FOREGROUND_COLOR, FL_BACKGROUND2_COLOR, 0.06f));

        const Columns col = text_columns();
        draw_badge(entry, col.search + PAD, top + (ROW_H - BADGE) / 2);

        fl_font(FL_HELVETICA, FL_NORMAL_SIZE);
        const int baseline = top + (ROW_H + fl_height()) / 2 - fl_descent();
        const int text_x = col.search + PAD + BADGE + BADGE_GAP;
        fl_color(FL_FOREGROUND_COLOR);
        // Not fl_draw()'s boxed form, which would take '@' for a symbol
        fl_draw(fit_line(entry.query, col.time - PAD - text_x).c_str(), text_x, baseline);
        fl_color(DIM);
        fl_draw(short_time(entry.time, now).c_str(), col.time + PAD, baseline);
        fl_draw(api_name(entry.api, entry.language), col.api + PAD, baseline);
    }
};

HistoryTable::HistoryTable(int x, int y, int w, int h) : Fl_Group(x, y, w, h){
    // The border goes around both the header and the rows
    box(FL_DOWN_BOX);
    color(FL_BACKGROUND2_COLOR);

    // Placed by place_scroll() and fit_rows()
    scroll = new SmoothScroll(x, y, w, h);
    // No border of its own: it's inside this one
    scroll->box(FL_FLAT_BOX);
    scroll->color(FL_BACKGROUND2_COLOR);
    rows = new HistoryRows(x, y, w, h);
    scroll->end();
    end();

    // Moves the rows along with the scroll
    place_scroll();
    fit_rows();
}

void HistoryTable::resize(int x, int y, int w, int h){
    Fl_Widget::resize(x, y, w, h);
    // Moves the rows along with it, scrolled as they were
    place_scroll();
    fit_rows();
}

void HistoryTable::place_scroll(){
    const int inner_y = y() + Fl::box_dy(box());
    scroll->resize(x() + Fl::box_dx(box()), inner_y + HEADER_H, w() - Fl::box_dw(box()),
                   h() - Fl::box_dh(box()) - HEADER_H);
}

void HistoryTable::fit_rows(){
    // On under the scrollbar, so a selected row's tint reaches the edge
    rows->size(scroll->inner_w(), std::max(static_cast<int>(rows->entries.size()) * ROW_H, scroll->h()));
    // Its scrollbar depends on the rows' height
    scroll->redraw();
}

void HistoryTable::scroll_to_top(){
    scroll->scroll_to_top();
}

void HistoryTable::entries(std::vector<const HistoryEntry*> entries, const char* empty_note){
    rows->empty_note = empty_note;
    int selected = -1;
    if (rows->selected_key){
        const auto& [query, api, language] = *rows->selected_key;
        const auto found = std::ranges::find_if(entries, [&](const HistoryEntry* e){
            return e->query == query && e->api == api && e->language == language;
        });
        if (found != entries.end()) selected = static_cast<int>(found - entries.begin());
    }
    const bool lost = rows->selected >= 0 && selected < 0;

    rows->entries = std::move(entries);
    rows->selected = selected;
    if (selected < 0) rows->selected_key.reset();
    // Found again on the next mouse move: it may be another row now
    rows->hovered = -1;
    fit_rows();

    if (lost && rows->select_listener) rows->select_listener();
}

const HistoryEntry* HistoryTable::selected() const {
    return rows->selected >= 0 ? rows->entries[rows->selected] : nullptr;
}

void HistoryTable::on_select(std::function<void()> listener){
    rows->select_listener = std::move(listener);
}

void HistoryTable::on_activate(std::function<void(const std::string& query, Api api, Language language)> listener){
    rows->activate_listener = std::move(listener);
}

void HistoryTable::on_delete(std::function<void(const std::string& query, Api api, Language language)> listener){
    rows->delete_listener = std::move(listener);
}

void HistoryTable::select(int row){
    rows->select(row);
}

int HistoryTable::selected_row() const {
    return rows->selected;
}

bool HistoryTable::handle_key(int key){
    return rows->key(key);
}

void HistoryTable::draw(){
    Fl_Group::draw();

    // The header, over the strip above the scroll
    const int left = x() + Fl::box_dx(box()), top = y() + Fl::box_dy(box());
    const int width = w() - Fl::box_dw(box());
    fl_draw_box(FL_FLAT_BOX, left, top, width, HEADER_H,
                fl_color_average(FL_BACKGROUND_COLOR, FL_BACKGROUND2_COLOR, 0.5f));
    fl_color(fl_color_average(FL_FOREGROUND_COLOR, FL_BACKGROUND2_COLOR, 0.15f));
    fl_xyline(left, top + HEADER_H - 1, left + width - 1);

    // Lined up with the rows' text
    const Columns col = rows->text_columns();
    for (const int divider : {col.time, col.api}) fl_yxline(divider, top + 6, top + HEADER_H - 7);

    fl_font(FL_HELVETICA, 12);
    fl_color(DIM);
    const int baseline = top + (HEADER_H + fl_height()) / 2 - fl_descent();
    fl_draw("Search", col.search + PAD, baseline);
    fl_draw("Time/Date", col.time + PAD, baseline);
    fl_draw("API", col.api + PAD, baseline);
}
