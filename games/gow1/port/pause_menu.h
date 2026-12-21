// God of War (SCES-53133) - the pause menu (M4; pause_menu.cpp).
#pragma once

#include <ps2host/flp_menu.h>

namespace gow1 {

// log_pause_movie=1: the pause movie's rows logged as it opens - from options_page.cpp's set-variable hook (0x144C30),
// after the game's own call.
void PauseMovieLog(const ps2host::flp::SetVarCall& call);

}  // namespace gow1
