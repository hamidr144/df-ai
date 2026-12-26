#include "ai.h"
#include "camera.h"
#include "config.h"

#include <algorithm>
#include <sstream>

#include "modules/Gui.h"
#include "modules/Items.h"
#include "modules/Maps.h"
#include "modules/Units.h"

#include "df/coord.h"
#include "df/global_objects.h"
#include "df/item.h"
#include "df/plotinfost.h"
#include "df/unit.h"
#include "df/viewscreen_dwarfmodest.h"
#include "df/world.h"

REQUIRE_GLOBAL(plotinfo);
REQUIRE_GLOBAL(world);

namespace
{
// Centre the view on pos with a raw view-coords write only.
// Gui::pauseRecenter is not usable here: it calls
// resetDwarfmodeView(), which unfollows (clears
// plotinfo->follow_unit / follow_item), so a paused follow would
// cancel itself on the first centering. setViewCoords moves the
// view without touching the follow target, paused or not.
// setViewCoords takes the viewport's top-left origin, so the
// target is centred by subtracting half the dwarfmode view size
// and clamping to the map (as DFHack's follow plugin does).
void center_view(df::coord pos)
{
    auto dims = Gui::getDwarfmodeViewDims();
    int32_t w = dims.map_x2 - dims.map_x1 + 1;
    int32_t h = dims.map_y2 - dims.map_y1 + 1;
    uint32_t blocks_x = 0, blocks_y = 0, blocks_z = 0;
    Maps::getSize(blocks_x, blocks_y, blocks_z);
    int32_t map_x = int32_t(blocks_x) * 16;
    int32_t map_y = int32_t(blocks_y) * 16;
    int32_t win_x = pos.x - w / 2;
    int32_t win_y = pos.y - h / 2;
    if (win_x < 0)
        win_x = 0;
    if (win_x > map_x - w)
        win_x = std::max(0, map_x - w);
    if (win_y < 0)
        win_y = 0;
    if (win_y > map_y - h)
        win_y = std::max(0, map_y - h);
    (void)Gui::setViewCoords(win_x, win_y, pos.z);
}
} // namespace

Camera::Camera(AI &) :
    update_counter(0)
{
    // The follow target itself lives in plotinfo, not on AI.
}

void Camera::update(color_ostream &)
{
    if (!config.camera)
    {
        return;
    }

    // Throttle: plugin_onupdate is frame-driven, so acting only on
    // every 100th pass gives roughly a second between centring
    // attempts and leaves the view to the user in between. The
    // counter advances on every enabled pass, even when the guards
    // below reject this pass, so a transient guard failure cannot
    // cause a burst of recentring once the view returns.
    ++update_counter;
    if (update_counter > 1000000)
    {
        update_counter = 0;
    }
    if ((update_counter % 100) != 0)
    {
        return;
    }

    if (!Core::getInstance().isMapLoaded() || !Core::getInstance().isWorldLoaded() || !world || !plotinfo)
    {
        return;
    }
    // Read-only dwarfmode check: centring is only meaningful while
    // the fortress view is showing.
    if (!Gui::getViewscreenByType<df::viewscreen_dwarfmodest>(0))
    {
        return;
    }

    // A unit target takes precedence over an item target. A stale
    // target (dead, removed, or at an invalid tile) is cleared
    // instead of centring on a position that no longer exists.
    if (plotinfo->follow_unit != -1)
    {
        df::unit *u = df::unit::find(plotinfo->follow_unit);
        if (!u || Units::isKilled(u))
        {
            // Removed, or killed but still findable in
            // world->units.active for a while: do not keep
            // centring on a corpse.
            plotinfo->follow_unit = -1;
            return;
        }
        df::coord pos = Units::getPosition(u);
        if (!Maps::isValidTilePos(pos))
        {
            plotinfo->follow_unit = -1;
            return;
        }
        center_view(pos);
    }
    else if (plotinfo->follow_item != -1)
    {
        df::item *item = df::item::find(plotinfo->follow_item);
        if (!item)
        {
            plotinfo->follow_item = -1;
            return;
        }
        df::coord pos = Items::getPosition(item);
        if (!Maps::isValidTilePos(pos))
        {
            plotinfo->follow_item = -1;
            return;
        }
        center_view(pos);
    }
}

std::string Camera::status()
{
    if (!config.camera)
    {
        return "camera disabled";
    }
    if (!Core::getInstance().isMapLoaded() || !Core::getInstance().isWorldLoaded() || !world || !plotinfo)
    {
        return "no map loaded";
    }

    std::ostringstream str;
    int32_t view_x = 0;
    int32_t view_y = 0;
    int32_t view_z = 0;
    // Gui::getViewCoords dereferences the window globals without a
    // null check, so only read them while the fortress view (which
    // owns them) is showing, mirroring update().
    if (Gui::getViewscreenByType<df::viewscreen_dwarfmodest>(0) && Gui::getViewCoords(view_x, view_y, view_z))
    {
        str << "view (" << view_x << ", " << view_y << ", " << view_z << ")";
    }
    else
    {
        str << "(view coords unavailable)";
    }

    if (plotinfo->follow_unit != -1)
    {
        if (df::unit *u = df::unit::find(plotinfo->follow_unit))
        {
            df::coord pos = Units::getPosition(u);
            if (Maps::isValidTilePos(pos))
            {
                str << ", following unit " << plotinfo->follow_unit << " at (" << pos.x << ", " << pos.y << ", " << pos.z << ")";
            }
            else
            {
                str << ", following unit " << plotinfo->follow_unit << " (invalid position)";
            }
        }
        else
        {
            str << ", following unit " << plotinfo->follow_unit << " (not found)";
        }
    }
    else if (plotinfo->follow_item != -1)
    {
        if (df::item *item = df::item::find(plotinfo->follow_item))
        {
            df::coord pos = Items::getPosition(item);
            if (Maps::isValidTilePos(pos))
            {
                str << ", following item " << plotinfo->follow_item << " at (" << pos.x << ", " << pos.y << ", " << pos.z << ")";
            }
            else
            {
                str << ", following item " << plotinfo->follow_item << " (invalid position)";
            }
        }
        else
        {
            str << ", following item " << plotinfo->follow_item << " (not found)";
        }
    }
    else
    {
        str << ", no follow target";
    }
    return str.str();
}
