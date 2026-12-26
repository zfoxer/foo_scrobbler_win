//
//  listenbrainz.cpp
//  foo_scrobbler_win
//
//  (c) 2025-2026 by Konstantinos Kyriakopoulos
//

#include "stdafx.h"

#include "listenbrainz.h"
#include "listenbrainz_client.h"
#include "settings.h"
#include "util.h"
#include "scrobble_pipeline.h"
#include "debug.h"

#include <foobar2000/SDK/foobar2000.h>
#include <foobar2000/SDK/threadPool.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <memory>

static const GUID GUID_CFG_LISTENBRAINZ_TOKEN = {
    0x55f1d67a, 0xadec, 0x4ff7, {0x8d, 0x6c, 0x96, 0xdd, 0xe3, 0x08, 0x25, 0x04}};

static const GUID GUID_CFG_LISTENBRAINZ_USERNAME = {
    0x2ed64899, 0xe0b6, 0x450a, {0xa7, 0x1c, 0xfc, 0x93, 0x6e, 0x57, 0xd1, 0x34}};

static const GUID GUID_CFG_LISTENBRAINZ_QUEUE_OWNER = {
    0x35d21852, 0xf835, 0x42b0, {0x8f, 0xca, 0xb3, 0x07, 0x50, 0x9d, 0xcf, 0x7d}};

static const GUID GUID_CFG_LISTENBRAINZ_PENDING_SCROBBLES = {
    0x5053ab0b, 0xccd1, 0x442a, {0xa3, 0xd7, 0x52, 0xbc, 0x59, 0x15, 0x47, 0xcf}};

static const GUID GUID_CFG_LISTENBRAINZ_DAILY_BUDGET = {
    0x4df81ed2, 0x9297, 0x4014, {0x96, 0x44, 0xd1, 0x27, 0xa5, 0x08, 0x5a, 0x02}};

static const GUID GUID_CFG_LISTENBRAINZ_SCROBBLES_TODAY = {
    0x4aa09578, 0xc0e8, 0x4a8f, {0x90, 0xaa, 0xa0, 0x7d, 0x91, 0x11, 0xc4, 0xac}};

static const GUID GUID_CFG_LISTENBRAINZ_DAY_STAMP = {
    0x87a1e193, 0x1b73, 0x420e, {0xb1, 0x93, 0x88, 0x26, 0x6d, 0x5d, 0x59, 0x8a}};

static cfg_string cfgListenBrainzToken(GUID_CFG_LISTENBRAINZ_TOKEN, "");
static cfg_string cfgListenBrainzUsername(GUID_CFG_LISTENBRAINZ_USERNAME, "");
static cfg_string cfgListenBrainzQueueOwner(GUID_CFG_LISTENBRAINZ_QUEUE_OWNER, "");
static cfg_string cfgListenBrainzPendingScrobbles(GUID_CFG_LISTENBRAINZ_PENDING_SCROBBLES, "");
static cfg_int cfgListenBrainzDailyBudget(GUID_CFG_LISTENBRAINZ_DAILY_BUDGET, 0);
static cfg_int cfgListenBrainzScrobblesToday(GUID_CFG_LISTENBRAINZ_SCROBBLES_TODAY, 0);
static cfg_int cfgListenBrainzDayStamp(GUID_CFG_LISTENBRAINZ_DAY_STAMP, 0);

static std::atomic<ListenBrainzFlow> flow{ListenBrainzFlow::Idle};
static ListenBrainzClient client;
static std::unique_ptr<ScrobblePipeline> pipeline;

bool listenbrainzIsAuthenticated()
{
    return !cfgListenBrainzToken.get().is_empty();
}

std::string listenbrainzToken()
{
    return cfgListenBrainzToken.get().c_str();
}

std::string listenbrainzUsername()
{
    return cfgListenBrainzUsername.get().c_str();
}

std::size_t listenbrainzPendingCount()
{
    ScrobblePipeline* scrobbler = listenbrainzScrobbler();
    return scrobbler ? scrobbler->pendingCount() : 0;
}

ListenBrainzFlow listenbrainzFlow()
{
    return flow.load();
}

ScrobblePipeline* listenbrainzScrobbler()
{
    if (!pipeline && client.hasAccount() && !core_api::is_shutting_down())
        pipeline = std::make_unique<ScrobblePipeline>(
            client, ScrobbleQueue::Store{cfgListenBrainzPendingScrobbles, cfgListenBrainzDailyBudget,
                                         cfgListenBrainzScrobblesToday, cfgListenBrainzDayStamp});
    return pipeline.get();
}

static void finishAuthentication(const std::string& token, const std::string& user)
{
    if (core_api::is_shutting_down())
        return;

    cfgListenBrainzToken.set(token.c_str());
    cfgListenBrainzUsername.set(user.c_str());
    flow.store(ListenBrainzFlow::Idle);
    FS_INFO("ListenBrainz authentication complete. User: " << user.c_str());
    scrobblingSetPaused(ScrobbleService::ListenBrainz, false);

    ScrobblePipeline* scrobbler = listenbrainzScrobbler();
    const pfc::string8 owner = cfgListenBrainzQueueOwner.get();
    if (!owner.is_empty() && user != owner.c_str())
        scrobbler->clearQueue();
    cfgListenBrainzQueueOwner.set(user.c_str());

    scrobbler->onAuthenticationRecovered();
    scrobbler->retryAsync();
}

void listenbrainzAuthenticate(std::string token)
{
    if (flow.load() == ListenBrainzFlow::Checking)
        return;

    token.erase(std::remove_if(token.begin(), token.end(), [](unsigned char c) { return std::isspace(c); }),
                token.end());
    if (token.empty())
    {
        flow.store(ListenBrainzFlow::AwaitingToken);
        fb2k::inWorkerThread([] { foo_scrobbler::util::openBrowserUrl("https://listenbrainz.org/settings/"); });
        return;
    }

    flow.store(ListenBrainzFlow::Checking);
    fb2k::inWorkerThread(
        [token]
        {
            std::string user;
            switch (listenbrainzValidateToken(token, user, fb2k::mainAborter()))
            {
            case ListenBrainzTokenCheck::Valid:
                fb2k::inMainThread([token, user] { finishAuthentication(token, user); });
                break;
            case ListenBrainzTokenCheck::Invalid:
                flow.store(ListenBrainzFlow::Rejected);
                break;
            case ListenBrainzTokenCheck::Failed:
                flow.store(ListenBrainzFlow::Failed);
                break;
            }
        });
}

void listenbrainzClearAuthentication(ListenBrainzFlow next)
{
    FS_DEBUG("ListenBrainz clearing cfg state.");

    const pfc::string8 user = cfgListenBrainzUsername.get();
    cfgListenBrainzToken.set("");
    if (next == ListenBrainzFlow::Cleared)
        cfgListenBrainzUsername.set("");
    flow.store(next);

    FS_INFO("ListenBrainz now authenticated=" << (listenbrainzIsAuthenticated() ? 1 : 0) << ", user='" << user << "'");
}

namespace
{
class ListenBrainzInitQuit : public initquit
{
  public:
    void on_quit() override
    {
        if (pipeline)
            pipeline->shutdown();
    }
};

initquit_factory_t<ListenBrainzInitQuit> listenbrainzInitQuitFactory;
} // namespace
