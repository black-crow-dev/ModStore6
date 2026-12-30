// The mods' pictures, fetched from where their authors put them, only when one is on screen, and kept on disk.
#pragma once
#include <memory>
#include <string>
#include "ui/canvas.h"

namespace ms::store::pictures {
// The picture cut and scaled to exactly this many pixels, or null while it is on its way (or can't be had). Asking again is
// free; one that nobody asks for any more isn't fetched.
std::shared_ptr<const ui::Pixels> get(const std::string& url, int width, int height);
bool failed(const std::string& url);
void open(void (*changed)());
void close();   // frees the memory and trims the folder
bool allowed(const std::string& url);
int64_t kept();           // bytes in the folder; -1 until measure() is through
void measure();
void forget();            // empties the folder
std::shared_ptr<const ui::Pixels> decode(const std::string& file, int width, int height);   // for the tests
}
