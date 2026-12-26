#include "ai.h"

#include "modules/World.h"

#include "df/global_objects.h"
#include "df/popup_message.h"
#include "df/world.h"

REQUIRE_GLOBAL(world);

void AI::unpause()
{
    if (!Core::getInstance().isMapLoaded() || !Core::getInstance().isWorldLoaded() || !world)
    {
        return;
    }
    // World::ReadPauseState() counts pending announcements as paused,
    // so the popups must be gone before SetPauseState(false) can take
    // effect. When nothing is paused and no popups are pending there
    // is nothing to do.
    if (!World::ReadPauseState() && world->status.popups.empty())
    {
        return;
    }
    // Popups are heap-allocated (see Gui::showPopupAnnouncement);
    // delete each one before clearing the vector so none leak.
    for (df::popup_message *popup : world->status.popups)
    {
        delete popup;
    }
    world->status.popups.clear();
    World::SetPauseState(false);
}
