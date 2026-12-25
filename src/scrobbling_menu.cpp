//
//  scrobbling_menu.cpp
//  foo_scrobbler_win
//
//  (c) 2025-2026 by Konstantinos Kyriakopoulos
//

#include "stdafx.h"

#include "scrobbling_menu.h"
#include "settings.h"
#include "lastfm_stats.h"
#include "listenbrainz_stats.h"
#include "scrobbling.h"

#include <foobar2000/SDK/foobar2000.h>

static const GUID GUID_SCROBBLING_MENU_GROUP = {
    0x9dd92f54, 0xbb91, 0x49a1, {0xaf, 0x09, 0x5f, 0x23, 0x9c, 0x7d, 0x17, 0x8f}};

static const GUID GUID_LASTFM_SUSPEND = {0x7e72e458, 0x3ac9, 0x4942, {0xad, 0xc3, 0x69, 0xf1, 0x13, 0xdb, 0x38, 0xef}};
static const GUID GUID_LISTENBRAINZ_SUSPEND = {
    0x4f9096fa, 0xf58b, 0x4a6a, {0x8f, 0xdf, 0xde, 0xba, 0x00, 0x8e, 0x8d, 0xda}};
static const GUID GUID_LASTFM_STATS = {0x8f4a8410, 0xd222, 0x456a, {0xbd, 0x55, 0xe5, 0x90, 0xf0, 0x15, 0xd4, 0xea}};
static const GUID GUID_LISTENBRAINZ_STATS = {
    0x8caf4abe, 0x1467, 0x4972, {0xa2, 0xe6, 0x42, 0x54, 0xdc, 0xb0, 0x26, 0x0b}};

namespace
{

static bool playbackMenuVisible()
{
    return foo_scrobbler::settings::showPlaybackMenu() && scrobblingAnyAuthenticated();
}

static ScrobbleStats& statsFor(t_uint32 index)
{
    return index == ScrobblingMenu::CMD_LASTFM_SUSPEND || index == ScrobblingMenu::CMD_LASTFM_STATS
               ? lastfmStats()
               : listenbrainzStats();
}

static ScrobbleService serviceFor(t_uint32 index)
{
    return index == ScrobblingMenu::CMD_LASTFM_SUSPEND ? ScrobbleService::Lastfm : ScrobbleService::ListenBrainz;
}

class ScrobblingMenuGroup : public mainmenu_group_popup_v2
{
  public:
    GUID get_guid() override
    {
        return GUID_SCROBBLING_MENU_GROUP;
    }
    GUID get_parent() override
    {
        return mainmenu_groups::playback;
    }
    t_uint32 get_sort_priority() override
    {
        return mainmenu_commands::sort_priority_dontcare;
    }
    void get_display_string(pfc::string_base& out) override
    {
        out = "Scrobbling";
    }
    bool popup_condition() override
    {
        return playbackMenuVisible();
    }
};

FB2K_SERVICE_FACTORY(ScrobblingMenuGroup);
} // namespace

t_uint32 ScrobblingMenu::get_command_count()
{
    return CMD_COUNT;
}

GUID ScrobblingMenu::get_command(t_uint32 index)
{
    switch (index)
    {
    case CMD_LASTFM_SUSPEND:
        return GUID_LASTFM_SUSPEND;
    case CMD_LISTENBRAINZ_SUSPEND:
        return GUID_LISTENBRAINZ_SUSPEND;
    case CMD_LASTFM_STATS:
        return GUID_LASTFM_STATS;
    case CMD_LISTENBRAINZ_STATS:
        return GUID_LISTENBRAINZ_STATS;
    default:
        uBugCheck();
    }
}

void ScrobblingMenu::get_name(t_uint32 index, pfc::string_base& out)
{
    switch (index)
    {
    case CMD_LASTFM_SUSPEND:
    case CMD_LISTENBRAINZ_SUSPEND:
        out = ((scrobblingIsPaused(serviceFor(index)) ? "Resume " : "Pause ") + statsFor(index).name + " scrobbling")
                  .c_str();
        break;
    case CMD_LASTFM_STATS:
    case CMD_LISTENBRAINZ_STATS:
        out = (statsFor(index).name + " Statistics").c_str();
        break;
    default:
        uBugCheck();
    }
}

bool ScrobblingMenu::get_description(t_uint32 index, pfc::string_base& out)
{
    switch (index)
    {
    case CMD_LASTFM_SUSPEND:
    case CMD_LISTENBRAINZ_SUSPEND:
        out = ("Pause scrobbling to " + statsFor(index).name + ".").c_str();
        return true;
    case CMD_LASTFM_STATS:
    case CMD_LISTENBRAINZ_STATS:
        out = ("Show " + statsFor(index).name + " statistics.").c_str();
        return true;
    default:
        return false;
    }
}

GUID ScrobblingMenu::get_parent()
{
    return GUID_SCROBBLING_MENU_GROUP;
}

t_uint32 ScrobblingMenu::get_sort_priority()
{
    return sort_priority_dontcare;
}

bool ScrobblingMenu::get_display(t_uint32 index, pfc::string_base& text, uint32_t& flags)
{
    flags = 0;
    if (!playbackMenuVisible() || statsFor(index).user().empty())
        return false;

    get_name(index, text);
    return true;
}

void ScrobblingMenu::execute(t_uint32 index, ctx_t)
{
    if (statsFor(index).user().empty())
        return;

    switch (index)
    {
    case CMD_LASTFM_SUSPEND:
    case CMD_LISTENBRAINZ_SUSPEND:
    {
        if (scrobblingIsPaused(serviceFor(index)))
        {
            scrobblingSetPaused(serviceFor(index), false);

            // The tracker notices the resume on its next playback tick and re-sends
            // Now Playing for the current track (NP-only path).

            // Do NOT retryAsync() here.
            // Queue will be retried on natural boundaries (next track -> onNowPlaying, stop -> retryAsync, etc).
        }
        else
        {
            scrobblingSetPaused(serviceFor(index), true);
        }
        break;
    }
    case CMD_LASTFM_STATS:
    case CMD_LISTENBRAINZ_STATS:
        showStatsWindow(statsFor(index));
        break;

    default:
        uBugCheck();
    }
}

static mainmenu_commands_factory_t<ScrobblingMenu> scrobblingMenuFactory;
