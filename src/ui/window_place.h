#pragma once

#include "core/settings.h"

class FramedWindow;
class SettingsStore;

// Opens win where it was last closed, even in an earlier run of the app,
// and keeps that in the settings' windows.*place each time it's closed.
// Call once, before win is first shown. settings must outlive win.
void remember_place(FramedWindow& win, SettingsStore& settings, WindowPlace WindowPlaces::* place);
