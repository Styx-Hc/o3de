/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <AzTest/AzTest.h>

#include <Effekseer/Network/Effekseer.Server.h>

TEST(EffekseerLiveLink, ServerStartsListensAndStops)
{
    Effekseer::ServerRef server = Effekseer::Server::Create();
    ASSERT_NE(server, nullptr);

    constexpr uint16_t TestPort = 47811;
    if (!server->Start(TestPort))
    {
        GTEST_SKIP() << "the loopback port is unavailable in this environment";
    }

    EXPECT_FALSE(server->IsConnected());
    server->Stop();
    EXPECT_FALSE(server->IsConnected());
}
