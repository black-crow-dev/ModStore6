// Add-on cars. s21carloader adds them to the game, and with VISE 1.3 the plugin Autoport does, which reads the download of a car
// as it is. Only one of the two: both write the game's table of vehicles. See docs/CARS.md.
#pragma once
#include <string>
#include <string_view>
#include <vector>
#include "store/library.h"

namespace ms::store::cars {
constexpr char kFolder[] = "@vise/autoport/cars/";   // where Autoport looks for them
constexpr char kLeast[] = "0.0.3";                   // older ones turn off the game's own check of its files
constexpr char kViseLeast[] = "1.3.0";
bool packed(const Installed& mod);                   // a car that is there for Autoport
bool autoport(const Installed& mod);
bool adds(const Installed& mod);                     // cars, or what adds them
std::string asleep(std::string_view place);          // the name of a car that is off: Autoport reads any other, whatever its ending

// What Autoport has made from the cars. It clears away some of that itself, but not once it is gone, and then VISE still shows them.
struct Made { std::vector<std::string> files, folders; };
Made made(const Installed& mod);                     // by Autoport itself: all of it. By a car: what was unpacked from it
std::vector<std::string> named();                    // cars Autoport has put in the list of VISE's menu
void unname(const std::vector<std::string>& cars);   // takes them out of it
}
