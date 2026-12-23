#include "ui/update_notice.h"

#include <exception>
#include <format>
#include <memory>

// FLTK
#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Window.H>
#include <FL/filename.H>
#include <FL/fl_draw.H>

#include "ui/theme.h"

// Its text's size, a bit over the status line's under it
static constexpr int TEXT_SIZE = 13;
// Inside the pill's ends, and between what's in it
static constexpr int PAD_LEFT = 12, PAD_RIGHT = 4, GAP = 8;
// The close button: a square the pill's height, with a × in it
static constexpr int CLOSE_W = UpdateNotice::H;

// A button that's only its label, with the hand cursor over it, like a
// link on a web page. Underlined unless it's a symbol like ×.
class TextButton : public Fl_Button {
public:
    TextButton(int x, int y, int w, int h, bool underline) : Fl_Button(x, y, w, h), underline(underline){
        box(FL_NO_BOX);
        clear_visible_focus();    // No dotted focus ring after a click
    }

    int handle(int event) override {
        const int handled = Fl_Button::handle(event);
        if (event == FL_ENTER) window()->cursor(FL_CURSOR_HAND);
        else if (event == FL_LEAVE || event == FL_HIDE) window()->cursor(FL_CURSOR_DEFAULT);
        return handled;
    }

protected:
    void draw() override {
        if (!label()) return;
        fl_font(labelfont(), labelsize());
        // Darker while it's held down
        fl_color(value() ? fl_color_average(labelcolor(), INK, 0.5f) : labelcolor());
        fl_draw(label(), x(), y(), w(), h(), FL_ALIGN_CENTER, nullptr, 0);
        if (!underline) return;
        const int text_w = static_cast<int>(fl_width(label()));
        const int baseline = y() + (h() - fl_height()) / 2 + fl_height() - fl_descent();
        const int left = x() + (w() - text_w) / 2;
        fl_line(left, baseline + 1, left + text_w - 1, baseline + 1);
    }

private:
    bool underline;
};

UpdateNotice::UpdateNotice(int center_x, int y) : Fl_Group(center_x, y, 0, H), center_x(center_x){
    // The pill is drawn by draw(), under the children
    box(FL_NO_BOX);

    text = new Fl_Box(center_x, y, 0, H);
    text->box(FL_NO_BOX);
    text->labelsize(TEXT_SIZE);
    text->labelcolor(INK);
    text->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE);

    link = new TextButton(center_x, y, 0, H, true);
    link->label("See what's new");
    link->labelsize(TEXT_SIZE);
    // Denim, and in the dark theme a lighter blue: denim on the pill's
    // dark tint is hard to read
    link->labelcolor(ICON);
    link->callback(on_link, this);

    close = new TextButton(center_x, y, CLOSE_W, H, false);
    close->label("×");
    close->labelsize(TEXT_SIZE + 3);
    close->labelcolor(DIM);
    close->tooltip("Hide it until Kodama starts again");
    close->callback(on_close, this);

    end();
    hide();    // Shown by show_release()
}

void UpdateNotice::check(std::string running, std::function<bool()> wanted){
    if (checked) return;
    checked = true;
    still_wanted = std::move(wanted);

    // The request can take seconds, and FLTK only redraws between
    // callbacks, so it's on a thread. The thread only hands its result
    // back through Fl::awake(); it never touches a widget itself.
    thread = std::jthread([this, running = std::move(running)](std::stop_token stop){
        try {
            std::optional<KodamaRelease> latest = latest_kodama_release(running, stop);
            if (!latest || !is_newer_version(latest->version, running)) return;
            Fl::awake(on_found, new Found{this, std::move(*latest)});
        } catch (const std::exception&){
            // Offline, rate-limited (GitHub allows 60 an hour), or quitting:
            // unasked, none of it is worth a word
        }
    });
}

void UpdateNotice::on_found(void* data){
    // unique_ptr so found is deleted when this returns
    std::unique_ptr<Found> found(static_cast<Found*>(data));
    UpdateNotice* self = found->notice;
    // Its last act was queueing this, so joining takes no time
    if (self->thread.joinable()) self->thread.join();
    if (self->still_wanted && !self->still_wanted()) return;
    self->show_release(std::move(found->release));
}

void UpdateNotice::show_release(KodamaRelease found){
    text->copy_label(std::format("Kodama {} is out.", found.version).c_str());
    link->copy_tooltip(found.url.c_str());
    release = std::move(found);

    // Each part as wide as its text, the pill around them, its middle
    // where it was asked to be
    fl_font(text->labelfont(), TEXT_SIZE);
    const int text_w = static_cast<int>(fl_width(text->label())) + 2;
    const int link_w = static_cast<int>(fl_width(link->label())) + 4;
    const int width = PAD_LEFT + text_w + GAP + link_w + CLOSE_W + PAD_RIGHT;
    const int left = center_x - width / 2;
    // Fl_Widget::resize() rather than the group's, which would stretch
    // the children from the old size
    Fl_Widget::resize(left, y(), width, H);
    text->resize(left + PAD_LEFT, y(), text_w, H);
    link->resize(text->x() + text_w + GAP, y(), link_w, H);
    close->resize(link->x() + link_w, y(), CLOSE_W, H);

    show();
    redraw();
    if (visibility_listener) visibility_listener();
}

void UpdateNotice::dismiss(){
    if (!visible()) return;
    hide();
    if (visibility_listener) visibility_listener();
}

void UpdateNotice::draw(){
    // Its ends are round, so what's behind the corners is the window's
    fl_color(parent() ? parent()->color() : FL_BACKGROUND_COLOR);
    fl_rectf(x(), y(), w(), h());
    fill_pill(x(), y(), w(), h(), DENIM_TINT);
    draw_children();
}

void UpdateNotice::on_link(Fl_Widget*, void* data){
    UpdateNotice* self = static_cast<UpdateNotice*>(data);
    if (!self->release) return;
    // The system's browser: ShellExecute on Windows, xdg-open on Linux.
    // Nothing to do if it fails: the notice stays, and the page can be
    // found on GitHub.
    char error[256];
    fl_open_uri(self->release->url.c_str(), error, sizeof error);
}

void UpdateNotice::on_close(Fl_Widget*, void* data){
    static_cast<UpdateNotice*>(data)->dismiss();
}
