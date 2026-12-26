/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <AzTest/AzTest.h>

#include <Effekseer/EffekseerBus.h>

#include <EffekseerSystemComponent.h>

#include <AzCore/Component/EntityId.h>
#include <AzCore/std/containers/vector.h>

#include <AzCore/RTTI/BehaviorContext.h>

namespace
{
    class FinishRecorder final : public EffekseerGem::EffekseerEffectNotificationBus::Handler
    {
    public:
        explicit FinishRecorder(AZ::EntityId entityId)
        {
            BusConnect(entityId);
        }

        ~FinishRecorder() override
        {
            BusDisconnect();
        }

        void OnEffectFinished(EffekseerGem::EffectHandle handle) override
        {
            m_finishedHandles.push_back(handle);
        }

        AZStd::vector<EffekseerGem::EffectHandle> m_finishedHandles;
    };
}

TEST(EffekseerPlayParams, DefaultsLeaveTheEffectInControl)
{
    const EffekseerGem::EffectPlayParams params;

    EXPECT_EQ(params.m_startFrame, 0u);
    EXPECT_EQ(params.m_randomSeed, 0);
    EXPECT_EQ(params.m_layer, 0u);
    EXPECT_FALSE(params.m_wireframe);
    EXPECT_FALSE(params.m_applyDynamicInputs);
    EXPECT_FALSE(params.m_hasTargetLocation);
    EXPECT_EQ(params.m_dynamicInputs[0], 0.0f);
    EXPECT_EQ(params.m_dynamicInputs[1], 0.0f);
    EXPECT_EQ(params.m_dynamicInputs[2], 0.0f);
    EXPECT_EQ(params.m_dynamicInputs[3], 0.0f);
    EXPECT_TRUE(params.m_externalModels.empty());
}

TEST(EffekseerNotifications, FinishReachesOnlyTheOwningEntity)
{
    const AZ::EntityId owner(17);
    const AZ::EntityId other(18);

    FinishRecorder ownerRecorder(owner);
    FinishRecorder otherRecorder(other);

    EffekseerGem::EffekseerEffectNotificationBus::Event(
        owner, &EffekseerGem::EffekseerEffectNotifications::OnEffectFinished,
        static_cast<EffekseerGem::EffectHandle>(7));

    ASSERT_EQ(ownerRecorder.m_finishedHandles.size(), 1u);
    EXPECT_EQ(ownerRecorder.m_finishedHandles[0], 7u);
    EXPECT_TRUE(otherRecorder.m_finishedHandles.empty());
}

TEST(EffekseerScripting, SetCollideWithWorldIsScriptable)
{
    AZ::BehaviorContext behaviorContext;
    EffekseerGem::EffekseerSystemComponent::Reflect(&behaviorContext);

    const auto* bus = behaviorContext.FindEBusByReflectedName("EffekseerEffectRequestBus");
    ASSERT_NE(bus, nullptr);
    EXPECT_TRUE(bus->m_events.find("SetCollideWithWorld") != bus->m_events.end());
}
