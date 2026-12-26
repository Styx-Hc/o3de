/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <AzTest/AzTest.h>

#include <Runtime/EffekseerPlaybackTime.h>

TEST(EffekseerPlaybackTime, AdvancesByDeltaTimesSpeed)
{
    float t = 0.0f;
    for (int tick = 0; tick < 60; ++tick)
    {
        t = EffekseerGem::AdvancePlaybackTime(t, 1.0f / 60.0f, 1.0f, false, false);
    }
    EXPECT_NEAR(t, 1.0f, 1e-4f);

    EXPECT_NEAR(EffekseerGem::AdvancePlaybackTime(0.0f, 0.5f, 2.0f, false, false), 1.0f, 1e-5f);
}

TEST(EffekseerPlaybackTime, FrozenWhilePausedOrStopped)
{
    EXPECT_FLOAT_EQ(EffekseerGem::AdvancePlaybackTime(5.0f, 0.1f, 1.0f, true, false), 5.0f);
    EXPECT_FLOAT_EQ(EffekseerGem::AdvancePlaybackTime(5.0f, 0.1f, 1.0f, false, true), 5.0f);
    EXPECT_FLOAT_EQ(EffekseerGem::AdvancePlaybackTime(5.0f, 0.1f, 1.0f, true, true), 5.0f);
}

TEST(EffekseerPlaybackTime, NonPositiveSpeedAdvancesNothing)
{
    EXPECT_FLOAT_EQ(EffekseerGem::AdvancePlaybackTime(2.0f, 0.1f, 0.0f, false, false), 2.0f);
    EXPECT_FLOAT_EQ(EffekseerGem::AdvancePlaybackTime(2.0f, 0.1f, -3.0f, false, false), 2.0f);
}

TEST(EffekseerPlaybackTime, HolderDefaultsToZero)
{
    EffekseerGem::EffekseerInstancePlaybackTime holder;
    EXPECT_FLOAT_EQ(holder.m_playbackSeconds, 0.0f);
}
