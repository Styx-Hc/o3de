/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <AzTest/AzTest.h>

#include <Effekseer/EffekseerBus.h>

#include <AzCore/std/containers/vector.h>
#include <AzCore/std/utility/pair.h>

namespace
{
    class TestCollisionHandler : public EffekseerGem::EffekseerCollisionRequestBus::Handler
    {
    public:
        TestCollisionHandler()
        {
            BusConnect();
        }

        ~TestCollisionHandler() override
        {
            BusDisconnect();
        }

        bool QueryCollision(
            const AZ::Vector3& start,
            const AZ::Vector3& end,
            AZ::Vector3& outPosition,
            AZ::Vector3& outNormal) override
        {
            m_queries.push_back(AZStd::make_pair(start, end));
            if (!m_hasHit)
            {
                return false;
            }
            outPosition = AZ::Vector3(1.0f, 2.0f, 3.0f);
            outNormal = AZ::Vector3::CreateAxisY();
            return true;
        }

        AZStd::vector<AZStd::pair<AZ::Vector3, AZ::Vector3>> m_queries;
        bool m_hasHit = false;
    };
}

TEST(EffekseerCollision, WithoutAHandlerNothingCollides)
{
    AZ::Vector3 position = AZ::Vector3::CreateZero();
    AZ::Vector3 normal = AZ::Vector3::CreateZero();

    EXPECT_FALSE(EffekseerGem::EffekseerCollision::Query(
        AZ::Vector3::CreateZero(), AZ::Vector3(0.0f, 0.0f, -10.0f), position, normal));
}

TEST(EffekseerCollision, AHandlerAnswersTheSweep)
{
    TestCollisionHandler handler;
    handler.m_hasHit = true;

    const AZ::Vector3 start(0.0f, 0.0f, 5.0f);
    const AZ::Vector3 end(0.0f, 0.0f, -5.0f);
    AZ::Vector3 position = AZ::Vector3::CreateZero();
    AZ::Vector3 normal = AZ::Vector3::CreateZero();

    ASSERT_TRUE(EffekseerGem::EffekseerCollision::Query(start, end, position, normal));
    EXPECT_TRUE(position.IsClose(AZ::Vector3(1.0f, 2.0f, 3.0f)));
    EXPECT_TRUE(normal.IsClose(AZ::Vector3::CreateAxisY()));

    ASSERT_EQ(handler.m_queries.size(), 1u);
    EXPECT_TRUE(handler.m_queries[0].first.IsClose(start));
    EXPECT_TRUE(handler.m_queries[0].second.IsClose(end));
}

TEST(EffekseerCollision, AHandlerCanReportNoHit)
{
    TestCollisionHandler handler;
    handler.m_hasHit = false;

    AZ::Vector3 position = AZ::Vector3::CreateZero();
    AZ::Vector3 normal = AZ::Vector3::CreateZero();
    EXPECT_FALSE(EffekseerGem::EffekseerCollision::Query(
        AZ::Vector3::CreateZero(), AZ::Vector3(0.0f, 0.0f, -10.0f), position, normal));
    EXPECT_EQ(handler.m_queries.size(), 1u);
}
