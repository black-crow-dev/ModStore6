// ModStore\settings.ini: what the player chose on the Settings page, or by hand.
#pragma once
#include <string>
#include "core/strings.h"

namespace ms::settings {
enum class Speaks { Auto, English, Portuguese };   // Auto: as Windows does

void load();         // writes the file with its defaults when it isn't there
int openKey();       // virtual-key code of the hotkey, 0 when turned off
std::string openKeyName();
bool lookForUpdates();          // of the store itself
bool updatesAlone();            // and put them in without asking
bool unreviewed();              // show the mods of the second list
bool hideAdult();               // those marked 18+
Speaks speaks();
Lang language();                // what that comes down to

// These also go in the file.
void openWith(const char* key);   // a name keyOf knows, or "Off"
void lookForUpdates(bool on);
void updateAlone(bool on);
void showUnreviewed(bool on);
void hideAdult(bool on);
void speak(Speaks how);

int keyOf(const char* name);   // "F3" gives VK_F3; F1 to F24 and a few others, else 0
}
