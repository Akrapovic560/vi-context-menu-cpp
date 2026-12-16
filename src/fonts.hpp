// The font of the interface: Inter (SIL Open Font License), carried inside the program.
#pragma once
#include "imgui.h"

namespace fonts {
// Rebuilds the atlas with Inter at this size (`body`) and a semi-bold one a little bigger (`title`).
void load(float pixels, ImFont** body, ImFont** title);
}  // namespace fonts
