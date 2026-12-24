// Work away from the store's thread. The threads start when there is work and end a few seconds after the last of it, so
// none exist while the player is playing.
#pragma once
#include <functional>

namespace ms::jobs {
void post(std::function<void()> job, bool first = false);   // first: before those that already wait
bool idle();          // nothing waits and nothing runs
void forget();        // drops those that haven't started
}
