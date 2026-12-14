#pragma once

#include "preferences.hpp"

class QWidget;

bool editPreferences(QWidget *parent, const PreferenceStore &store, Preferences base,
                     int deepest, Preferences &saved, bool showShortcuts);
