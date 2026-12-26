#include "ai.h"

#include "modules/World.h"

#include "df/global_objects.h"
#include "df/popup_message.h"
#include "df/world.h"

REQUIRE_GLOBAL(world);

bool AI::unpause()
{
    if (!Core::getInstance().isMapLoaded() || !Core::getInstance().isWorldLoaded() || !world)
    {
        return false;
    }
    // World::ReadPauseState() counts pending announcements as paused,
    // so the popups must be gone before SetPauseState(false) can take
    // effect. When nothing is paused and no popups are pending there
    // is nothing to do.
    if (!World::ReadPauseState() && world->status.popups.empty())
    {
        return true;
    }
    // Popups are heap-allocated (see Gui::showPopupAnnouncement);
    // delete each one before clearing the vector so none leak.
    for (df::popup_message *popup : world->status.popups)
    {
        delete popup;
    }
    world->status.popups.clear();
    World::SetPauseState(false);
    // SetPauseState only clears *pause_state; a UI screen holding
    // the pause (ReadPauseState terms such as info.open) keeps the
    // game paused, which state APIs alone cannot clear. Report the
    // truth instead of claiming success.
    return !World::ReadPauseState();
}
