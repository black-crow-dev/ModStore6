// ModStore\settings.ini, for the few things a player may want to change by hand.
#pragma once

namespace ms::settings {
void load();         // writes the file with its defaults when it isn't there
int openKey();       // virtual-key code of the hotkey, 0 when turned off
const char* openKeyName();
bool lookForUpdates();          // of the store itself
bool updatesAlone();            // and put them in without asking
void updateAlone(bool on);      // also in the file
int keyOf(const char* name);   // "F3" gives VK_F3; F1 to F24 and a few others, else 0
}
