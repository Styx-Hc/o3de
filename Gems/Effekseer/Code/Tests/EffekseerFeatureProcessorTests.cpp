/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <AzTest/AzTest.h>

#include <Rendering/EffekseerFeatureProcessor.h>
#include <EffekseerTestUtils.h>

#include <AzCore/Serialization/SerializeContext.h>

TEST(EffekseerFeatureProcessorReflection, ClassDataExistsForTheFeatureProcessorFactory)
{
    EffekseerGemTest::ScopedGenericClassInfoCleanup genericClassInfoCleanup;
    AZ::SerializeContext serializeContext;
    EffekseerGem::EffekseerFeatureProcessor::Reflect(&serializeContext);

    EXPECT_NE(serializeContext.FindClassData(azrtti_typeid<EffekseerGem::EffekseerFeatureProcessor>()), nullptr);
}

namespace
{
    using DrawGroup = EffekseerGem::EffekseerFeatureProcessor::DrawGroup;

    DrawGroup Resolve(bool visible, bool stopped, bool wireframe)
    {
        return EffekseerGem::EffekseerFeatureProcessor::ResolveDrawGroup(visible, stopped, wireframe);
    }
}

TEST(EffekseerWireframeGrouping, OnlyTheFlaggedInstanceIsWireframe)
{
    EXPECT_EQ(Resolve(true, false, true), DrawGroup::Wireframe);
    EXPECT_EQ(Resolve(true, false, false), DrawGroup::Normal);
}

TEST(EffekseerWireframeGrouping, HiddenInstancesDrawInNeitherGroup)
{
    EXPECT_EQ(Resolve(false, false, true), DrawGroup::None);
    EXPECT_EQ(Resolve(false, false, false), DrawGroup::None);
    EXPECT_EQ(Resolve(false, true, true), DrawGroup::None);
}

TEST(EffekseerWireframeGrouping, StoppedInstancesFadeOutSolid)
{
    EXPECT_EQ(Resolve(true, true, true), DrawGroup::Normal);
    EXPECT_EQ(Resolve(true, true, false), DrawGroup::Normal);
}

namespace
{
    using ShaderAssetState = EffekseerGem::EffekseerFeatureProcessor::ShaderAssetState;
    using ShaderAssetEvent = EffekseerGem::EffekseerFeatureProcessor::ShaderAssetEvent;

    ShaderAssetState Next(ShaderAssetState from, ShaderAssetEvent event)
    {
        return EffekseerGem::EffekseerFeatureProcessor::NextShaderAssetState(from, event);
    }
}

TEST(EffekseerShaderAssetStateMachine, HappyPathGoesRequestedThenReady)
{
    EXPECT_EQ(Next(ShaderAssetState::Unrequested, ShaderAssetEvent::ResolveSucceeded), ShaderAssetState::Requested);
    EXPECT_EQ(Next(ShaderAssetState::Requested, ShaderAssetEvent::AssetReady), ShaderAssetState::Ready);
}

TEST(EffekseerShaderAssetStateMachine, ResolveFailureAndLoadErrorGiveUp)
{
    EXPECT_EQ(Next(ShaderAssetState::Unrequested, ShaderAssetEvent::ResolveFailed), ShaderAssetState::GivenUp);
    EXPECT_EQ(Next(ShaderAssetState::Requested, ShaderAssetEvent::AssetError), ShaderAssetState::GivenUp);
}

TEST(EffekseerShaderAssetStateMachine, RearmOnlyFromGivenUp)
{
    EXPECT_EQ(Next(ShaderAssetState::GivenUp, ShaderAssetEvent::Rearm), ShaderAssetState::Unrequested);
    EXPECT_EQ(Next(ShaderAssetState::Ready, ShaderAssetEvent::Rearm), ShaderAssetState::Ready);
    EXPECT_EQ(Next(ShaderAssetState::Unrequested, ShaderAssetEvent::Rearm), ShaderAssetState::Unrequested);
    EXPECT_EQ(Next(ShaderAssetState::Requested, ShaderAssetEvent::Rearm), ShaderAssetState::Requested);
}

TEST(EffekseerShaderAssetStateMachine, UnexpectedEventsLeaveStateUnchanged)
{
    EXPECT_EQ(Next(ShaderAssetState::Unrequested, ShaderAssetEvent::AssetReady), ShaderAssetState::Unrequested);
    EXPECT_EQ(Next(ShaderAssetState::Unrequested, ShaderAssetEvent::AssetError), ShaderAssetState::Unrequested);
    EXPECT_EQ(Next(ShaderAssetState::Requested, ShaderAssetEvent::ResolveSucceeded), ShaderAssetState::Requested);
    EXPECT_EQ(Next(ShaderAssetState::Requested, ShaderAssetEvent::ResolveFailed), ShaderAssetState::Requested);
    EXPECT_EQ(Next(ShaderAssetState::Ready, ShaderAssetEvent::ResolveSucceeded), ShaderAssetState::Ready);
    EXPECT_EQ(Next(ShaderAssetState::Ready, ShaderAssetEvent::ResolveFailed), ShaderAssetState::Ready);
    EXPECT_EQ(Next(ShaderAssetState::Ready, ShaderAssetEvent::AssetReady), ShaderAssetState::Ready);
    EXPECT_EQ(Next(ShaderAssetState::Ready, ShaderAssetEvent::AssetError), ShaderAssetState::Ready);
    EXPECT_EQ(Next(ShaderAssetState::GivenUp, ShaderAssetEvent::ResolveSucceeded), ShaderAssetState::GivenUp);
    EXPECT_EQ(Next(ShaderAssetState::GivenUp, ShaderAssetEvent::ResolveFailed), ShaderAssetState::GivenUp);
    EXPECT_EQ(Next(ShaderAssetState::GivenUp, ShaderAssetEvent::AssetReady), ShaderAssetState::GivenUp);
    EXPECT_EQ(Next(ShaderAssetState::GivenUp, ShaderAssetEvent::AssetError), ShaderAssetState::GivenUp);
}

TEST(EffekseerWireframeGrouping, MixedInstancesSplitIntoBothGroups)
{
    struct State
    {
        bool m_visible;
        bool m_stopped;
        bool m_wireframe;
    };
    const State states[] = {
        { true, false, false },
        { true, false, true },
        { true, false, false },
        { true, true, true },
        { false, false, true },
    };

    int normal = 0;
    int wireframe = 0;
    int none = 0;
    for (const State& state : states)
    {
        switch (Resolve(state.m_visible, state.m_stopped, state.m_wireframe))
        {
        case DrawGroup::Normal: ++normal; break;
        case DrawGroup::Wireframe: ++wireframe; break;
        case DrawGroup::None: ++none; break;
        }
    }
    EXPECT_EQ(normal, 3);
    EXPECT_EQ(wireframe, 1);
    EXPECT_EQ(none, 1);
}
