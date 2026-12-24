// ModStore\ModStore.log. The log of the run before is kept as ModStore.previous.log.
#pragma once

namespace ms {
void openLog();
void log(const char* format, ...);   // any thread; UTF-8
}
