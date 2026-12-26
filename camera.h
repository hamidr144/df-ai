#pragma once

#include "dfhack_shared.h"

#include <string>

class AI;

// State-only camera follow. Centres the dwarfmode view on the unit or
// item named by plotinfo->follow_unit / plotinfo->follow_item, using
// direct DFHack state APIs only. No synthetic input, no viewscreen
// driving, and no target selection: a follow target is set by the
// player or another DFHack tool, never chosen here.
class Camera
{
    // plugin_onupdate passes seen while the camera is enabled.
    // update() acts only every 100th pass so it does not fight the
    // user scrolling the view.
    uint32_t update_counter;

public:
    Camera(AI & ai);
    ~Camera() = default;

    void update(color_ostream & out);
    std::string status();
};
