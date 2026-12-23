#include "ui/dictionary_updater.h"

#include <chrono>
#include <exception>
#include <format>
#include <memory>

// FLTK
#include <FL/Fl.H>
#include <FL/fl_ask.H>

#include "core/frequency_list.h"
#include "core/pitch_accent.h"
#include "core/settings.h"
#include "core/word_lookup.h"
#include "ui/settings_store.h"

// The least time between two progress updates, like ModelDownloader's
static constexpr auto UPDATE_INTERVAL = std::chrono::milliseconds(100);
// How long "later" lasts
static constexpr std::int64_t ASK_AGAIN_AFTER = 7 * 24 * 60 * 60;

static std::int64_t now_seconds(){
    return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
}

using State = DictionaryUpdater::State;
using Status = DictionaryUpdater::Status;

DictionaryUpdater::DictionaryUpdater(SettingsStore& settings)
    : settings(settings), language(settings.get().general.language){
    settings_listener = settings.add_listener([this]{ follow_language(); });
}

DictionaryUpdater::~DictionaryUpdater(){
    settings.remove_listener(settings_listener);
}

void DictionaryUpdater::follow_language(){
    if (settings.get().general.language == language) return;
    language = settings.get().general.language;
    installed_.reset();
    installed_path_.clear();
    installed_lacks_english_ = false;
    looked = false;
    // Otherwise on_update() does it once what's running is done
    if (!busy()) start(Reason::Picked);
    else notify();
}

void DictionaryUpdater::check_at_start(){
    start(Reason::Unasked);
}

void DictionaryUpdater::update(){
    start(Reason::Asked);
}

void DictionaryUpdater::cancel(){
    // Does nothing if the thread has already ended or never started
    thread.request_stop();
}

void DictionaryUpdater::start(Reason reason, std::optional<DictionaryRelease> release){
    if (busy()) return;
    // One that ended by handing back its last update, which is still on
    // its way: its state can't be told from idle, so wait for it here
    if (thread.joinable()) thread.join();

    state_ = {.status = Status::Checking, .language = language, .done = 0, .total = 0, .error = {}, .up_to_date = false};
    notify();
    const bool may_offer = now_seconds() - dictionary_declined(settings.get(), language) >= ASK_AGAIN_AFTER;

    // The thread gets what it needs by value, and hands everything back
    // through Fl::awake(); it never touches this object's state itself
    thread = std::jthread([this, reason, may_offer, language = language, release = std::move(release)](std::stop_token stop) mutable {
        const auto post = [language](Update update){
            update.language = language;
            Fl::awake(on_update, new Update(std::move(update)));
        };
        // Doing status, done of total through it
        const auto busy_state = [language](Status status, std::uint64_t done = 0, std::uint64_t total = 0){
            return State{status, language, done, total, {}, false};
        };
        // Done, or never started
        const auto idle_state = [language](bool up_to_date = false){
            return State{Status::Idle, language, 0, 0, {}, up_to_date};
        };
        const auto finish = [&](State state, std::optional<DictionaryRelease> offer = std::nullopt){
            post({.updater = this, .state = std::move(state), .finished = true, .offer = std::move(offer)});
        };

        // Opens the dictionary if nothing has yet, which takes a moment
        std::shared_ptr<const Dictionary> dictionary = current_dictionary(language);
        // And the frequency list and pitch accents, for the same reason.
        // They're of Japanese words.
        if (language == Language::Japanese){
            current_frequencies();
            current_pitch_accents();
        }
        // Without one, the language that was just picked can't look anything
        // up. Japanese has jisho.org meanwhile, so there it's asked first.
        const bool get_it = reason == Reason::Picked && !dictionary && language != Language::Japanese;
        const bool unasked = reason != Reason::Asked && !get_it;
        const auto post_installed = [&](State state){
            Update update{.updater = this, .state = std::move(state), .looked = true};
            if (dictionary){
                update.installed = dictionary->info();
                update.installed_path = dictionary->path();
                update.installed_lacks_english = lacks_english(language, *dictionary);
            }
            post(std::move(update));
        };

        try {
            if (!release){
                // Young enough: nothing to do until it's older
                if (unasked && dictionary && dictionary_age_days(dictionary->info()) < DICTIONARY_MAX_AGE_DAYS){
                    post_installed(busy_state(Status::Checking));
                    return finish(idle_state());
                }
                post_installed(busy_state(Status::Checking));
                if (unasked && !may_offer) return finish(idle_state());

                DictionaryRelease latest;
                try {
                    latest = latest_dictionary_release(language, dictionary ? &dictionary->info() : nullptr);
                } catch (const std::exception&){
                    // Offline, most likely. Unasked, that's not worth a
                    // word; asked, it is.
                    if (unasked) return finish(idle_state());
                    throw;
                }
                // The same one is worth getting again for its English words,
                // but only if it's asked for
                const bool again = reason == Reason::Asked && dictionary && lacks_english(language, *dictionary);
                if (!again && !is_newer(latest, dictionary ? &dictionary->info() : nullptr))
                    return finish(idle_state(true));
                // The user decides, on the UI thread
                if (unasked) return finish(idle_state(), std::move(latest));
                release = std::move(latest);
            }

            auto last_update = std::chrono::steady_clock::now();
            const auto progress = [&](Status status){
                return [&, status](std::uint64_t done, std::uint64_t total){
                    const auto now = std::chrono::steady_clock::now();
                    if (now - last_update < UPDATE_INTERVAL) return;
                    last_update = now;
                    post({.updater = this, .state = busy_state(status, done, total)});
                };
            };
            post({.updater = this, .state = busy_state(Status::Downloading)});
            update_dictionary(language, *release, progress(Status::Downloading), progress(Status::Converting), stop);

            // From here on lookups use the new one
            reload_dictionary();
            dictionary = current_dictionary(language);
            post_installed(busy_state(Status::Converting, 1, 1));
            finish(idle_state(true));
        } catch (const DownloadCancelled&){
            finish(idle_state());
        } catch (const std::exception& e){
            finish({Status::Failed, language, 0, 0, e.what(), false});
        }
    });
}

void DictionaryUpdater::on_update(void* data){
    // unique_ptr so update is deleted when this returns
    std::unique_ptr<Update> update(static_cast<Update*>(data));
    DictionaryUpdater* self = update->updater;

    // Its last act was queueing this, so it's ending, if it hasn't
    // already: joining takes no time. FLTK runs these in the order they
    // were queued, so no progress update can come after this one.
    if (update->finished && self->thread.joinable()) self->thread.join();

    self->state_ = std::move(update->state);
    const bool current = update->language == self->language;
    if (update->looked && current){
        self->looked = true;
        self->installed_ = std::move(update->installed);
        self->installed_path_ = std::move(update->installed_path);
        self->installed_lacks_english_ = update->installed_lacks_english;
    }
    self->notify();
    // Switched meanwhile: on to the language there is now
    if (update->finished && !self->looked) self->start(Reason::Picked);
    else if (update->offer && current) self->offer(*update->offer);
}

void DictionaryUpdater::offer(const DictionaryRelease& release){
    const LanguageInfo& info = language_info(language);
    const bool japanese = language == Language::Japanese;
    // Jitendex's title has its date in it already
    const std::string name = release.title.empty() ? "revision " + release.revision
                           : japanese ? release.title : release.title + " " + release.revision;
    const std::string message = installed_
        ? std::format("A newer{} dictionary is out: {}.\n\n"
                      "The one installed is {} days old{}.\n"
                      "Get the new one now? It's about {} MB, and takes a minute or two.",
                      japanese ? "" : std::string(" ") + info.name, name, dictionary_age_days(*installed_),
                      japanese ? ", and its licence asks that it's kept up to date" : "", info.dictionary_mb)
        : std::format("No{} dictionary is installed, so words {}.\n\n"
                      "Get {} now? It's about {} MB, and takes a minute or two.",
                      japanese ? "" : std::string(" ") + info.name,
                      japanese ? "are looked up on jisho.org" : "can't be looked up", name, info.dictionary_mb);
    // Modal: waits for an answer. 0 is the first button, and Escape.
    const Language asked = language;
    if (fl_choice("%s", "Later", "Get it", nullptr, message.c_str()) == 1){
        // The language can't be switched while it waits
        start(Reason::Asked, release);
    } else {
        settings.update([asked](Settings& s){ set_dictionary_declined(s, asked, now_seconds()); });
    }
}

int DictionaryUpdater::add_listener(std::function<void()> listener){
    listeners.emplace_back(next_listener_id, std::move(listener));
    return next_listener_id++;
}

void DictionaryUpdater::remove_listener(int id){
    std::erase_if(listeners, [id](const auto& entry){ return entry.first == id; });
}

void DictionaryUpdater::notify(){
    // A copy, so a listener can add or remove listeners
    const auto current = listeners;
    for (const auto& [id, listener] : current) listener();
}
