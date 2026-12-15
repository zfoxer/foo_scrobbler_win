//
//  lastfm_core.cpp
//  foo_scrobbler_win
//
//  (c) 2025-2026 by Konstantinos Kyriakopoulos
//

#include "stdafx.h"

#include "lastfm_core.h"

static const GUID GUID_CFG_LASTFM_PENDING_SCROBBLES = {
    0xc036ebfb, 0xbe8b, 0x4aa1, {0x8c, 0x72, 0x43, 0x31, 0x33, 0xc8, 0x7f, 0xf9}};

static const GUID GUID_CFG_LASTFM_DAILY_BUDGET = {
    0x63ba0191, 0x2700, 0x43c9, {0x86, 0x24, 0xbc, 0xec, 0xd0, 0x35, 0x66, 0x34}};

static const GUID GUID_CFG_LASTFM_SCROBBLES_TODAY = {
    0x2f909abc, 0x5b2c, 0x480a, {0xa5, 0x65, 0x00, 0x8a, 0x99, 0x0a, 0x91, 0xbb}};

static const GUID GUID_CFG_LASTFM_DAY_STAMP = {
    0xd1d5509e, 0xbb26, 0x451a, {0x89, 0x56, 0x89, 0x32, 0x4e, 0x12, 0x49, 0xb7}};

static cfg_string cfgLastfmPendingScrobbles(GUID_CFG_LASTFM_PENDING_SCROBBLES, "");

static cfg_int cfgLastfmDailyBudget(GUID_CFG_LASTFM_DAILY_BUDGET,
                                    900 // default to revise if needed
);

static cfg_int cfgLastfmScrobblesToday(GUID_CFG_LASTFM_SCROBBLES_TODAY, 0);

static cfg_int cfgLastfmDayStamp(GUID_CFG_LASTFM_DAY_STAMP, 0);

LastfmCore& LastfmCore::instance()
{
    static LastfmCore g;
    return g;
}

LastfmCore::LastfmCore()
    : m_client(), m_scrobbler(m_client, {cfgLastfmPendingScrobbles, cfgLastfmDailyBudget, cfgLastfmScrobblesToday,
                                         cfgLastfmDayStamp}),
      m_authenticator(m_client, m_scrobbler) // LastfmClient implements ILastfmAuthApi
{
}
