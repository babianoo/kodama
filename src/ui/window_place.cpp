#include "ui/window_place.h"

#include "ui/framed_window.h"
#include "ui/settings_store.h"

void remember_place(FramedWindow& win, SettingsStore& settings, WindowPlace WindowPlaces::* place){
    const WindowPlace& saved = settings.get().windows.*place;
    if (saved.saved) win.place(saved.x, saved.y);
    win.on_hide([&settings, place](int x, int y){
        const WindowPlace& saved = settings.get().windows.*place;
        // update() saves the file, so not when nothing changed
        if (saved.saved && saved.x == x && saved.y == y) return;
        settings.update([place, x, y](Settings& s){ s.windows.*place = {true, x, y}; });
    });
}
