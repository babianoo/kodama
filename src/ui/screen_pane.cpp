#include "ui/screen_pane.h"

#include <algorithm>
#include <cmath>
#include <exception>
#include <format>

// FLTK
#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Group.H>

#include "core/heap.h"
#include "core/http.h"
#include "core/ocr_models.h"
#include "core/settings.h"
#include "core/text_reader.h"
#include "ui/crop_view.h"
#include "ui/frame_strip.h"
#include "ui/key_hint.h"
#include "ui/lookup_panels.h"
#include "ui/settings_store.h"
#include "ui/theme.h"

// The screenshot fills the width, so a 16:9 screen's text can be read in
// it. With the row of screenshots under it, it's a little smaller, so the
// window still fits a 1080p screen.
static constexpr int MARGIN = 10;
static constexpr int SCREENSHOT_H = 552;
static constexpr int STRIP_H = FrameStrip::HEIGHT;
static constexpr int SCREENSHOT_WITH_STRIP_H = SCREENSHOT_H - STRIP_H - MARGIN;
static constexpr int BTN_H = 28;
static constexpr int WHOLE_W = 120;
// Read shows its key, so it's wider
static constexpr int READ_W = 150;
static constexpr int ANKI_W = 120;
static constexpr int TRANSLATE_W = 100;
// The text read and its lookups, under the buttons
static constexpr int PANELS_H = 250;
static constexpr int PANE_H = SCREENSHOT_H + MARGIN + BTN_H + MARGIN + PANELS_H;

ScreenPane::ScreenPane(int x, int y, int w, SettingsStore& settings, TranslationMemory& translations)
    : settings(settings){
    // Becomes the current group, so what's made next goes in it
    group_ = new Fl_Group(x, y, w, PANE_H);
    group_->resizable(nullptr);

    crop_view = new CropView(x, y, w, SCREENSHOT_H);
    crop_view->tooltip("Drag around the text to read only that, e.g. the text box.\nHold Shift to keep its shape.");
    crop_view->on_change([this]{
        save_area();
        // What was read in the others was in the rectangle there was
        std::ranges::fill(texts, std::nullopt);
        read();
    });

    // Shown with more than one screenshot, under the smaller screenshot
    frame_strip = new FrameStrip(x, y + SCREENSHOT_WITH_STRIP_H + MARGIN, w, STRIP_H);
    frame_strip->tooltip("Screenshots taken every few seconds before the capture. Click one to read it instead.");
    frame_strip->on_pick([this](int index){ pick(index); });
    frame_strip->hide();

    const int row_y = y + SCREENSHOT_H + MARGIN;
    whole_btn = new Fl_Button(x, row_y, WHOLE_W, BTN_H, "Whole screen");
    whole_btn->box(FL_ROUND_UP_BOX);
    whole_btn->clear_visible_focus();
    whole_btn->tooltip("Read all the text on the screen");
    whole_btn->callback(on_whole, this);

    const int read_x = x + w - READ_W;
    const int anki_x = read_x - MARGIN - ANKI_W;
    const int translate_x = anki_x - MARGIN - TRANSLATE_W;
    const int info_x = x + WHOLE_W + MARGIN;
    area_info = new Fl_Box(info_x, row_y, translate_x - MARGIN - info_x, BTN_H);
    area_info->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE | FL_ALIGN_CLIP);
    area_info->labelcolor(DIM);

    translate_btn = new Fl_Button(translate_x, row_y, TRANSLATE_W, BTN_H, "Translate");
    translate_btn->box(FL_ROUND_UP_BOX);
    translate_btn->clear_visible_focus();
    translate_btn->tooltip("Translate this text (Ctrl+T)");
    translate_btn->shortcut(FL_CTRL | 't');
    translate_btn->callback(on_translate, this);

    anki_btn = new Fl_Button(anki_x, row_y, ANKI_W, BTN_H, "Add to Anki");
    anki_btn->box(FL_ROUND_UP_BOX);
    main_button(anki_btn);
    anki_btn->clear_visible_focus();
    anki_btn->tooltip("Make a card of the word looked up and this text (Ctrl+N)");
    anki_btn->shortcut(FL_CTRL | 'n');
    anki_btn->callback([](Fl_Widget*, void* data){
        ScreenPane* self = static_cast<ScreenPane*>(data);
        if (self->anki_listener) self->anki_listener();
    }, this);

    read_btn = new KeyButton(read_x, row_y, READ_W, BTN_H, nullptr, "Enter");
    read_btn->clear_visible_focus();
    read_btn->shortcut(FL_Enter);
    read_btn->tooltip("Read the text in the rectangle again (Enter)");
    read_btn->callback(on_read, this);

    // The rest: the text read, and the lookup panel
    const int panel_y = row_y + BTN_H + MARGIN;
    panels_ = std::make_unique<LookupPanels>(x, panel_y, w, PANELS_H, translations);
    panels_->on_change([this]{
        refresh_buttons();
        if (text_listener) text_listener();
    });

    refresh_buttons();
    group_->end();
}

ScreenPane::~ScreenPane(){
    Fl::remove_timeout(on_unload_timeout, this);
    // jobs then goes with the members, stopping and joining each thread
}

int ScreenPane::height() const {
    return PANE_H;
}

void ScreenPane::open(const std::vector<ScreenFrame>* new_frames, double captured_at, std::string new_app,
                      std::string new_screenshot_error, Language new_language){
    // Its text would be of the screenshot there was
    cancel();
    frames = new_frames;
    app = std::move(new_app);
    screenshot_error = std::move(new_screenshot_error);
    language = new_language;
    panels_->language(language);
    const int count = frames ? static_cast<int>(frames->size()) : 0;
    texts.assign(static_cast<size_t>(count), std::nullopt);
    translate_pending = false;

    // The one taken when the shortcut was pressed, the last
    const bool strip = count > 1;
    if (strip) frame_strip->show();
    else frame_strip->hide();
    crop_view->size(crop_view->w(), strip ? SCREENSHOT_WITH_STRIP_H : SCREENSHOT_H);
    frame_strip->frames(strip ? frames : nullptr, captured_at, count - 1);
    group_->redraw();
    pick(count - 1);
}

void ScreenPane::close(){
    cancel();
    visible = false;
    translate_pending = false;
    // Not kept any longer than they're needed
    crop_view->image(nullptr);
    frame_strip->frames(nullptr, 0, -1);
    picture = {};
    frames = nullptr;
    texts.clear();
    picked = -1;
    panels_->clear();
}

void ScreenPane::pick(int index){
    // A reading of the one there was isn't of this one
    cancel();
    picked = index;
    // Let go of the one there was before it's replaced
    crop_view->image(nullptr);
    picture = {};
    std::string error = screenshot_error.empty() ? "No screenshot was taken." : screenshot_error;
    if (frames && index >= 0 && index < static_cast<int>(frames->size())){
        try {
            picture = (*frames)[static_cast<size_t>(index)].picture();
        } catch (const std::exception& e){
            error = e.what();
        }
    }
    crop_view->image(picture.empty() ? nullptr : &picture);
    restore_area();
    refresh_area_info();
    crop_view->redraw();

    if (picture.empty()) panels_->show_note(std::format("No screenshot to read: {}", error));
    else if (const std::optional<std::string>& text = texts[static_cast<size_t>(index)]; text) show_read_text(*text);
    else if (visible) read();
    else panels_->show_note("Not read yet. Press Enter to read it.");
    refresh_buttons();
}

void ScreenPane::restore_area(){
    if (picture.empty()) return;
    // The part kept for this game, if any; all of it otherwise. As
    // fractions, so it fits screenshots of any size.
    const auto& areas = settings.get().screen_text.areas;
    const double w = picture.width, h = picture.height;
    if (const auto it = areas.find(app); it != areas.end()){
        const ScreenArea& a = it->second;
        crop_view->crop({static_cast<int>(std::lround(a.x * w)), static_cast<int>(std::lround(a.y * h)),
                         static_cast<int>(std::lround(a.w * w)), static_cast<int>(std::lround(a.h * h))});
    } else {
        // Clamped to the screenshot, so all of it
        crop_view->crop({0, 0, 1 << 20, 1 << 20});
    }
}

void ScreenPane::shown(){
    visible = true;
    if (!reading && !picture.empty() && picked >= 0 && !texts[static_cast<size_t>(picked)]) read();
    else if (translate_pending){
        translate_pending = false;
        panels_->auto_translate(settings.get());
    }
}

void ScreenPane::read_ahead(){
    if (reading || picture.empty() || picked < 0 || texts[static_cast<size_t>(picked)]) return;
    if (ocr_models_installed()) read();
}

void ScreenPane::refresh_area_info(){
    const std::string game = app.empty() ? "" : std::format(" Kept for {}.", app);
    if (picture.empty()) area_info->copy_label("");
    else if (crop_view->whole()) area_info->copy_label("Reading it all. Drag around text to read just that.");
    else area_info->copy_label(std::format("Reading the part in the rectangle.{}", game).c_str());
    area_info->redraw();
}

void ScreenPane::refresh_buttons(){
    read_btn->label(reading ? "Reading..." : "Read");
    if (reading || picture.empty()) read_btn->deactivate();
    else read_btn->activate();
    if (picture.empty() || crop_view->whole()) whole_btn->deactivate();
    else whole_btn->activate();
    if (panels_->text().empty()){
        translate_btn->deactivate();
        anki_btn->deactivate();
    } else {
        translate_btn->activate();
        anki_btn->activate();
    }
}

void ScreenPane::save_area(){
    if (picture.empty()) return;
    const Rect r = crop_view->crop();
    const double w = picture.width, h = picture.height;
    settings.update([&](Settings& s){
        if (crop_view->whole()) s.screen_text.areas.erase(app);
        else s.screen_text.areas[app] = {r.x / w, r.y / h, r.w / w, r.h / h};
    });
    refresh_area_info();
}

void ScreenPane::on_whole(Fl_Widget*, void* data){
    auto* self = static_cast<ScreenPane*>(data);
    // Clamped to the screenshot, so all of it
    self->crop_view->crop({0, 0, 1 << 20, 1 << 20});
    self->crop_view->redraw();
    self->save_area();
    std::ranges::fill(self->texts, std::nullopt);
    self->read();
}

void ScreenPane::on_read(Fl_Widget*, void* data){
    static_cast<ScreenPane*>(data)->read();
}

void ScreenPane::read(){
    if (picture.empty() || picked < 0) return;
    // Its text would be of the rectangle there was
    cancel();

    const unsigned id = next_job_id++;
    reading = id;
    panels_->show_note(ocr_models_installed() ? "Reading the screen..."
                                              : "Downloading the models that read the screen (about 30 MB)...");
    refresh_buttons();

    // Only added back once no reading is running
    Fl::remove_timeout(on_unload_timeout, this);

    // Readings take turns on the reader: one still running stops at its
    // next line, since it was cancelled above
    jobs.push_back({id, std::jthread([this, id, frame = picked, part = crop(picture, crop_view->crop()),
                                  written = language](std::stop_token stop){
        auto* result = new ReadResult{.pane = this, .id = id, .frame = frame};
        try {
            const std::lock_guard lock(reader_mutex);
            if (!stop.stop_requested()){
                if (!ocr_models_installed()) download_ocr_models({}, stop);
                if (!reader)
                    reader = std::make_unique<TextReader>(ocr_file_path(OCR_FILES[0]), ocr_file_path(OCR_FILES[1]),
                                                          ocr_file_path(OCR_FILES[2]));
                result->text = reader->read(part, written, stop);
            }
        } catch (const DownloadCancelled&){
            // Cancelled: not shown anyway
        } catch (const std::exception& e){
            result->error = e.what();
        }
        Fl::awake(on_read_done, result);
    })});
}

void ScreenPane::cancel(){
    if (!reading) return;
    // Its result still comes, to join the thread, but isn't shown
    for (Job& job : jobs)
        if (job.id == reading) job.thread.request_stop();
    reading = 0;
    refresh_buttons();
}

void ScreenPane::on_read_done(void* data){
    // unique_ptr so result is deleted when this returns
    std::unique_ptr<ReadResult> result(static_cast<ReadResult*>(data));
    ScreenPane* self = result->pane;

    // Its last act was queueing this, so joining takes no time
    const auto job = std::ranges::find(self->jobs, result->id, &Job::id);
    if (job != self->jobs.end()){
        job->thread.join();
        self->jobs.erase(job);
    }
    if (self->jobs.empty()) Fl::add_timeout(UNLOAD_AFTER, on_unload_timeout, self);

    // Cancelled, or replaced by another
    if (result->id != self->reading) return;
    self->reading = 0;

    if (!result->error.empty())
        self->panels_->show_note(std::format("Couldn't read the screen: {}", result->error));
    else {
        if (result->frame >= 0 && result->frame < static_cast<int>(self->texts.size()))
            self->texts[static_cast<size_t>(result->frame)] = result->text;
        self->show_read_text(result->text);
    }
    self->refresh_buttons();
}

void ScreenPane::on_unload_timeout(void* data){
    // read() removes it, and it's only added back once every reading's
    // thread has ended, so none is using the reader
    static_cast<ScreenPane*>(data)->reader.reset();
    // Without it, each time they're freed and loaded again takes more
    return_free_memory();
}

void ScreenPane::show_read_text(const std::string& text){
    if (text.empty()){
        panels_->show_note("No text found there. Drag around the text in the screenshot to read it.");
        return;
    }
    panels_->show_text(text);
    // Not sent to be translated until it's looked at
    translate_pending = !visible;
    if (visible) panels_->auto_translate(settings.get());
}

void ScreenPane::on_translate(Fl_Widget*, void* data){
    auto* self = static_cast<ScreenPane*>(data);
    self->panels_->translate(self->settings.get());
}
