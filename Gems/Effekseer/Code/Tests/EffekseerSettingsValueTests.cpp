/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <AzTest/AzTest.h>

#include <AzCore/std/containers/vector.h>
#include <AzCore/std/string/string.h>

#include <EffekseerTestUtils.h>

#include <Effekseer.h>

class EffekseerSettingsValues : public ::testing::Test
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

protected:
    static constexpr float OneFrame = 1.0f;

    static constexpr int MaxTicks = 3600;

    static constexpr int32_t SeededRunSeed = 1234;

    bool HasSampleEffect() const
    {
        return !m_effectBytes.empty();
    }

    Effekseer::ManagerRef MakeManagerWithEffect(Effekseer::EffectRef& outEffect)
    {
        Effekseer::ManagerRef manager = Effekseer::Manager::Create(64);
        if (manager == nullptr)
        {
            return nullptr;
        }
        outEffect = Effekseer::Effect::Create(
            manager, m_effectBytes.data(), static_cast<int32_t>(m_effectBytes.size()));
        return manager;
    }

    static Effekseer::Handle PlayWithStartFrame(
        Effekseer::Manager& manager, const Effekseer::EffectRef& effect, int32_t startFrame = 0)
    {
        Effekseer::Manager::PlayParameter parameter;
        parameter.Effect = effect;
        parameter.StartFrame = startFrame;
        return manager.Play(parameter);
    }

    static int FinishTicks(
        Effekseer::Manager& manager, Effekseer::Handle handle, float frameStep = OneFrame, int maxTicks = MaxTicks)
    {
        for (int tick = 1; tick <= maxTicks; ++tick)
        {
            manager.Update(frameStep);
            if (!manager.Exists(handle))
            {
                return tick;
            }
        }
        return -1;
    }

    static AZStd::vector<int32_t> CountTrace(
        Effekseer::Manager& manager, Effekseer::Handle handle, int ticks, float frameStep = OneFrame)
    {
        AZStd::vector<int32_t> trace;
        trace.reserve(static_cast<size_t>(ticks) + 1);
        for (int tick = 0; tick < ticks; ++tick)
        {
            trace.push_back(manager.GetInstanceCount(handle));
            manager.Update(frameStep);
        }
        trace.push_back(manager.GetInstanceCount(handle));
        return trace;
    }

    static int TraceUntilFinished(
        Effekseer::Manager& manager, Effekseer::Handle handle, float frameStep,
        AZStd::vector<int32_t>& outTrace, int maxTicks = MaxTicks)
    {
        int tick = 0;
        while (tick < maxTicks && manager.Exists(handle))
        {
            outTrace.push_back(manager.GetInstanceCount(handle));
            manager.Update(frameStep);
            ++tick;
        }
        return manager.Exists(handle) ? -1 : tick;
    }

    static int32_t MaxOf(const AZStd::vector<int32_t>& trace)
    {
        int32_t max = 0;
        for (const int32_t value : trace)
        {
            max = value > max ? value : max;
        }
        return max;
    }

    AZStd::string m_path;
    AZStd::vector<AZ::u8> m_effectBytes;
    Effekseer::ManagerRef m_manager;
    Effekseer::EffectRef m_effect;
};

TEST_F(EffekseerSettingsValues, SimulationRateIsFrameUnits)
{
    if (!HasSampleEffect())
    {
        GTEST_SKIP() << "The sample effect is not available in this test runner.";
    }

    Effekseer::EffectRef effect;
    Effekseer::ManagerRef manager = MakeManagerWithEffect(effect);
    ASSERT_NE(manager, nullptr);
    ASSERT_NE(effect, nullptr);

    Effekseer::Handle fine = PlayWithStartFrame(*manager.Get(), effect);
    ASSERT_GE(fine, 0);
    manager->SetRandomSeed(fine, SeededRunSeed);
    const int fineTicks = FinishTicks(*manager.Get(), fine);
    ASSERT_GT(fineTicks, 0) << "the sample did not finish within " << MaxTicks << " frames";

    Effekseer::Handle coarse = PlayWithStartFrame(*manager.Get(), effect);
    ASSERT_GE(coarse, 0);
    manager->SetRandomSeed(coarse, SeededRunSeed);
    const int coarseTicks = FinishTicks(*manager.Get(), coarse, 6.0f);
    ASSERT_GT(coarseTicks, 0);

    const float fineFrames = static_cast<float>(fineTicks);
    const float coarseFrames = static_cast<float>(coarseTicks) * 6.0f;
    const float tolerance = fineFrames * 0.05f < 6.0f ? 6.0f : fineFrames * 0.05f;
    EXPECT_NEAR(coarseFrames, fineFrames, tolerance);
}

TEST_F(EffekseerSettingsValues, SpeedScalesTheSimulation)
{
    if (!HasSampleEffect())
    {
        GTEST_SKIP() << "The sample effect is not available in this test runner.";
    }

    Effekseer::EffectRef effect;
    Effekseer::ManagerRef manager = MakeManagerWithEffect(effect);
    ASSERT_NE(manager, nullptr);
    ASSERT_NE(effect, nullptr);

    Effekseer::Handle baseline = PlayWithStartFrame(*manager.Get(), effect);
    ASSERT_GE(baseline, 0);
    manager->SetRandomSeed(baseline, SeededRunSeed);
    AZStd::vector<int32_t> baselineTrace;
    const int baselineTicks = TraceUntilFinished(*manager.Get(), baseline, OneFrame, baselineTrace);
    ASSERT_GT(baselineTicks, 0) << "the sample did not finish within " << MaxTicks << " frames";
    ASSERT_GT(MaxOf(baselineTrace), 0)
        << "GetInstanceCount stayed zero for the whole run - it is not observable headless, and "
           "every count-based assertion below would pass vacuously";

    const int compareTicks = 10;
    ASSERT_LT(static_cast<size_t>(compareTicks * 2), baselineTrace.size());
    Effekseer::Handle fast = PlayWithStartFrame(*manager.Get(), effect);
    ASSERT_GE(fast, 0);
    manager->SetRandomSeed(fast, SeededRunSeed);
    manager->SetSpeed(fast, 2.0f);
    const AZStd::vector<int32_t> fastTrace = CountTrace(*manager.Get(), fast, compareTicks);
    ASSERT_GT(MaxOf(fastTrace), 0) << "the speed-2 run emitted nothing in " << compareTicks << " ticks";
    for (int tick = 0; tick <= compareTicks; ++tick)
    {
        EXPECT_EQ(fastTrace[static_cast<size_t>(tick)], baselineTrace[static_cast<size_t>(tick * 2)])
            << "at tick " << tick << " (speed 2) vs tick " << (tick * 2) << " (speed 1)";
    }

    const int fastTicks = FinishTicks(*manager.Get(), fast);
    ASSERT_GT(fastTicks, 0);
    const float half = static_cast<float>(baselineTicks) * 0.5f;
    EXPECT_NEAR(static_cast<float>(fastTicks), half, half * 0.15f + 1.0f);
}

TEST_F(EffekseerSettingsValues, PauseFreezesTheInstance)
{
    if (!HasSampleEffect())
    {
        GTEST_SKIP() << "The sample effect is not available in this test runner.";
    }

    Effekseer::EffectRef effect;
    Effekseer::ManagerRef manager = MakeManagerWithEffect(effect);
    ASSERT_NE(manager, nullptr);
    ASSERT_NE(effect, nullptr);

    Effekseer::Handle handle = PlayWithStartFrame(*manager.Get(), effect);
    ASSERT_GE(handle, 0);
    manager->SetRandomSeed(handle, SeededRunSeed);

    for (int tick = 0; tick < 30; ++tick)
    {
        manager->Update(OneFrame);
    }
    ASSERT_GT(manager->GetInstanceCount(handle), 0) << "the sample had not emitted after 30 frames";
    ASSERT_TRUE(manager->Exists(handle));

    manager->SetPaused(handle, true);
    const int32_t frozen = manager->GetInstanceCount(handle);
    for (int tick = 0; tick < 120; ++tick)
    {
        manager->Update(OneFrame);
    }
    EXPECT_EQ(manager->GetInstanceCount(handle), frozen) << "a paused instance kept simulating";
    EXPECT_TRUE(manager->Exists(handle)) << "a paused instance was removed";

    manager->SetPaused(handle, false);
    for (int tick = 0; tick < 30; ++tick)
    {
        manager->Update(OneFrame);
    }

    Effekseer::EffectRef controlEffect;
    Effekseer::ManagerRef controlManager = MakeManagerWithEffect(controlEffect);
    ASSERT_NE(controlManager, nullptr);
    ASSERT_NE(controlEffect, nullptr);
    Effekseer::Handle control = PlayWithStartFrame(*controlManager.Get(), controlEffect);
    ASSERT_GE(control, 0);
    controlManager->SetRandomSeed(control, SeededRunSeed);
    for (int tick = 0; tick < 60; ++tick)
    {
        controlManager->Update(OneFrame);
    }

    EXPECT_EQ(manager->GetInstanceCount(handle), controlManager->GetInstanceCount(control))
        << "after the pause was lifted the instance diverged from the never-paused control with "
           "the same seed";
}

TEST_F(EffekseerSettingsValues, RandomSeedReplayIsDeterministic)
{
    if (!HasSampleEffect())
    {
        GTEST_SKIP() << "The sample effect is not available in this test runner.";
    }

    auto runSeeded = [this](int32_t seed)
    {
        Effekseer::EffectRef effect;
        Effekseer::ManagerRef manager = MakeManagerWithEffect(effect);
        EXPECT_NE(manager, nullptr);
        EXPECT_NE(effect, nullptr);
        if (manager == nullptr || effect == nullptr)
        {
            return AZStd::vector<int32_t>{};
        }
        Effekseer::Handle handle = PlayWithStartFrame(*manager.Get(), effect);
        EXPECT_GE(handle, 0);
        if (handle < 0)
        {
            return AZStd::vector<int32_t>{};
        }
        manager->SetRandomSeed(handle, seed);
        return CountTrace(*manager.Get(), handle, 30);
    };

    const AZStd::vector<int32_t> first = runSeeded(SeededRunSeed);
    const AZStd::vector<int32_t> second = runSeeded(SeededRunSeed);
    ASSERT_FALSE(first.empty());
    ASSERT_GT(MaxOf(first), 0)
        << "GetInstanceCount stayed zero - the determinism comparison below would be vacuous";
    EXPECT_EQ(first, second) << "the same seed replayed differently";
}

TEST_F(EffekseerSettingsValues, StartFrameSkipsTheTimeline)
{
    if (!HasSampleEffect())
    {
        GTEST_SKIP() << "The sample effect is not available in this test runner.";
    }

    Effekseer::EffectRef effect;
    Effekseer::ManagerRef manager = MakeManagerWithEffect(effect);
    ASSERT_NE(manager, nullptr);
    ASSERT_NE(effect, nullptr);

    Effekseer::Handle full = PlayWithStartFrame(*manager.Get(), effect);
    ASSERT_GE(full, 0);
    manager->SetRandomSeed(full, SeededRunSeed);
    const int totalTicks = FinishTicks(*manager.Get(), full);
    ASSERT_GT(totalTicks, 0) << "the sample did not finish within " << MaxTicks << " frames";

    const int32_t startFrame = totalTicks / 4 >= 1 ? totalTicks / 4 : 1;
    Effekseer::Handle late = PlayWithStartFrame(*manager.Get(), effect, startFrame);
    ASSERT_GE(late, 0);
    manager->SetRandomSeed(late, SeededRunSeed);
    const int lateTicks = FinishTicks(*manager.Get(), late);
    ASSERT_GT(lateTicks, 0) << "an effect started mid-timeline never finished";

    const float expected = static_cast<float>(totalTicks - startFrame);
    EXPECT_NEAR(static_cast<float>(lateTicks), expected, expected * 0.10f + 2.0f);
}

TEST_F(EffekseerSettingsValues, DynamicInputAndLayerAreAccepted)
{
    if (!HasSampleEffect())
    {
        GTEST_SKIP() << "The sample effect is not available in this test runner.";
    }

    Effekseer::EffectRef effect;
    Effekseer::ManagerRef manager = MakeManagerWithEffect(effect);
    ASSERT_NE(manager, nullptr);
    ASSERT_NE(effect, nullptr);

    Effekseer::Handle handle = PlayWithStartFrame(*manager.Get(), effect);
    ASSERT_GE(handle, 0);

    manager->SetDynamicInput(handle, 0, 0.5f);
    manager->SetLayer(handle, 2);

    int ticks = 0;
    while (ticks < 10 && manager->Exists(handle))
    {
        manager->Update(OneFrame);
        ++ticks;
    }
    EXPECT_GT(ticks, 0) << "the instance did not simulate a single frame after the calls";
}
