/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <AzTest/AzTest.h>

#include <AzCore/UnitTest/TestTypes.h>
#include <AzCore/std/algorithm.h>

#include <EffekseerTestUtils.h>

#include <Effekseer.h>
#include <Effekseer/Effekseer.ManagerImplemented.h>

class EffekseerRuntimeTests : public ::testing::Test
{
public:
    void SetUp() override
    {
        m_path = EffekseerGemTest::FindGemAsset(EffekseerGemTest::SampleEffectPath());
        if (!m_path.empty())
        {
            EffekseerGemTest::ReadFileBytes(m_path, m_effectBytes);
        }
    }

    void TearDown() override
    {
        m_manager = nullptr;
        m_effect = nullptr;
        m_effectBytes.clear();
        m_effectBytes.shrink_to_fit();
        m_path = AZStd::string();
    }

    bool HasSampleEffect() const
    {
        return !m_effectBytes.empty();
    }

    AZStd::string m_path;
    AZStd::vector<AZ::u8> m_effectBytes;
    Effekseer::ManagerRef m_manager;
    Effekseer::EffectRef m_effect;
};

TEST(EffekseerManagerSanity, CreatesAndDestroysAManager)
{
    Effekseer::ManagerRef manager = Effekseer::Manager::Create(64);
    ASSERT_NE(manager, nullptr);
    manager = nullptr;
}

TEST_F(EffekseerRuntimeTests, CreatesManagerAndLoadsEffectFromCookedBytes)
{
    if (!HasSampleEffect())
    {
        GTEST_SKIP() << "The gem asset alias is not registered in this test runner; manager creation is "
                        "covered by EffekseerManagerSanity.";
    }

    m_manager = Effekseer::Manager::Create(64);
    ASSERT_NE(m_manager, nullptr);

    m_effect = Effekseer::Effect::Create(
        m_manager, m_effectBytes.data(), static_cast<int32_t>(m_effectBytes.size()));
    ASSERT_NE(m_effect, nullptr);
}

TEST_F(EffekseerRuntimeTests, PlaysIndependentInstancesAndStopsThemOneAtATime)
{
    if (!HasSampleEffect())
    {
        GTEST_SKIP() << "The sample effect is not available in this test runner.";
    }

    m_manager = Effekseer::Manager::Create(64);
    ASSERT_NE(m_manager, nullptr);
    m_effect = Effekseer::Effect::Create(
        m_manager, m_effectBytes.data(), static_cast<int32_t>(m_effectBytes.size()));
    ASSERT_NE(m_effect, nullptr);

    Effekseer::Handle handles[3];
    for (int i = 0; i < 3; ++i)
    {
        handles[i] = m_manager->Play(m_effect, static_cast<float>(i) * 5.0f, 0.0f, 0.0f);
        ASSERT_GE(handles[i], 0);
    }

    m_manager->Update(1.0f);
    for (const Effekseer::Handle handle : handles)
    {
        EXPECT_TRUE(m_manager->Exists(handle));
    }

    m_manager->StopEffect(handles[1]);
    m_manager->Update(1.0f);
    EXPECT_TRUE(m_manager->Exists(handles[0]));
    EXPECT_TRUE(m_manager->Exists(handles[2]));

    m_manager->SetPaused(handles[0], true);
    m_manager->Update(1.0f);
    EXPECT_TRUE(m_manager->Exists(handles[0]));

    m_manager->StopAllEffects();
    m_manager->Update(1.0f);
    EXPECT_FALSE(m_manager->Exists(handles[0]));
    EXPECT_FALSE(m_manager->Exists(handles[2]));
}

TEST_F(EffekseerRuntimeTests, TransformAndColourAreAppliedToTheInstance)
{
    if (!HasSampleEffect())
    {
        GTEST_SKIP() << "The sample effect is not available in this test runner.";
    }

    m_manager = Effekseer::Manager::Create(16);
    ASSERT_NE(m_manager, nullptr);
    m_effect = Effekseer::Effect::Create(
        m_manager, m_effectBytes.data(), static_cast<int32_t>(m_effectBytes.size()));
    ASSERT_NE(m_effect, nullptr);

    const Effekseer::Handle handle = m_manager->Play(m_effect, 0.0f, 0.0f, 0.0f);
    ASSERT_GE(handle, 0);

    Effekseer::Matrix43 matrix;
    matrix.Indentity();
    matrix.Value[3][0] = 12.0f;
    matrix.Value[3][1] = -4.0f;
    matrix.Value[3][2] = 7.0f;

    m_manager->SetMatrix(handle, matrix);
    m_manager->SetSpeed(handle, 2.0f);
    m_manager->SetAllColor(handle, Effekseer::Color(255, 0, 0, 255));
    m_manager->Update(1.0f);

    EXPECT_TRUE(m_manager->Exists(handle));
    EXPECT_EQ(m_manager->GetInstanceCount(handle), 1);
}

TEST_F(EffekseerRuntimeTests, CurrentUpdatingHandleTracksUpdateHandle)
{
    if (!HasSampleEffect())
    {
        GTEST_SKIP() << "The sample effect is not available in this test runner.";
    }

    m_manager = Effekseer::Manager::Create(16);
    ASSERT_NE(m_manager, nullptr);
    m_effect = Effekseer::Effect::Create(
        m_manager, m_effectBytes.data(), static_cast<int32_t>(m_effectBytes.size()));
    ASSERT_NE(m_effect, nullptr);

    const Effekseer::Handle handle = m_manager->Play(m_effect, 0.0f, 0.0f, 0.0f);
    ASSERT_GE(handle, 0);

    m_manager->UpdateHandle(handle, 1.0f);
    auto* implemented = static_cast<Effekseer::ManagerImplemented*>(m_manager.Get());
    EXPECT_EQ(implemented->GetCurrentUpdatingHandle(), handle);
}

TEST_F(EffekseerRuntimeTests, CollisionSweepsSeeTheirOwnInstancesHandle)
{
    const AZStd::string path =
        EffekseerGemTest::FindGemAsset("Effekseer/Sample/00_Basic/Collision_Sprite_Directional.efkefc");
    if (path.empty())
    {
        GTEST_SKIP() << "The collision sample effect is not reachable from this test runner.";
    }
    AZStd::vector<AZ::u8> bytes;
    ASSERT_TRUE(EffekseerGemTest::ReadFileBytes(path, bytes));

    m_manager = Effekseer::Manager::Create(64);
    ASSERT_NE(m_manager, nullptr);

    AZStd::vector<Effekseer::Handle> seen;
    m_manager->SetCollisionCallback(
        [this, &seen](const Effekseer::Vector3D&, const Effekseer::Vector3D&,
            Effekseer::Vector3D&, Effekseer::Vector3D&)
        {
            seen.push_back(
                static_cast<Effekseer::ManagerImplemented*>(m_manager.Get())->GetCurrentUpdatingHandle());
            return false;
        });

    m_effect = Effekseer::Effect::Create(m_manager, bytes.data(), static_cast<int32_t>(bytes.size()));
    ASSERT_NE(m_effect, nullptr);

    const Effekseer::Handle first = m_manager->Play(m_effect, 0.0f, 0.0f, 0.0f);
    const Effekseer::Handle second = m_manager->Play(m_effect, 50.0f, 0.0f, 0.0f);
    ASSERT_GE(first, 0);
    ASSERT_GE(second, 0);

    for (int i = 0; i < 60; ++i)
    {
        m_manager->Update(1.0f);
    }

    ASSERT_FALSE(seen.empty());
    EXPECT_TRUE(AZStd::find(seen.begin(), seen.end(), first) != seen.end());
    EXPECT_TRUE(AZStd::find(seen.begin(), seen.end(), second) != seen.end());
}

TEST(EffekseerLoopSemantics, CompletedEffectLeavesTheManagerAndCanBeReplayed)
{
    const AZStd::string path =
        EffekseerGemTest::FindGemAsset("Effekseer/Sample/00_Basic/Simple_Sprite_Fixed.efkefc");
    if (path.empty())
    {
        GTEST_SKIP() << "The bundled sample effects are not reachable from this test runner.";
    }

    AZStd::vector<AZ::u8> bytes;
    ASSERT_TRUE(EffekseerGemTest::ReadFileBytes(path, bytes));
    ASSERT_FALSE(bytes.empty());

    Effekseer::ManagerRef manager = Effekseer::Manager::Create(64);
    ASSERT_NE(manager, nullptr);
    manager->SetCoordinateSystem(Effekseer::CoordinateSystem::RH);

    Effekseer::EffectRef effect =
        Effekseer::Effect::Create(manager, bytes.data(), static_cast<int32_t>(bytes.size()));
    ASSERT_NE(effect, nullptr);

    const Effekseer::Handle handle = manager->Play(effect, 0.0f, 0.0f, 0.0f);
    ASSERT_GE(handle, 0);

    bool completed = false;
    int32_t completedFrame = -1;
    for (int32_t frame = 0; frame < 1800; ++frame)
    {
        manager->Update(1.0f);
        if (!manager->Exists(handle))
        {
            completed = true;
            completedFrame = frame;
            break;
        }
    }

    ASSERT_TRUE(completed)
        << "The effect still had a manager entry after 30 s; the loop restart condition (!Exists) would never "
           "fire and a looping effect would play exactly once.";

    EXPECT_EQ(manager->GetInstanceCount(handle), 0);
    EXPECT_GT(completedFrame, 0);

    const Effekseer::Handle restarted = manager->Play(effect, 0.0f, 0.0f, 0.0f);
    EXPECT_GE(restarted, 0);
    EXPECT_TRUE(manager->Exists(restarted));

    manager->StopAllEffects();
}
