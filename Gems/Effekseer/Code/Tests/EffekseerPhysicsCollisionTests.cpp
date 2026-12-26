/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <AzTest/AzTest.h>

#include <Physics/EffekseerPhysicsCollision.h>

#include <AzCore/Interface/Interface.h>
#include <AzCore/Math/MathUtils.h>
#include <AzCore/std/limits.h>

#include <AzFramework/Physics/Common/PhysicsEvents.h>
#include <AzFramework/Physics/Common/PhysicsJoint.h>
#include <AzFramework/Physics/Common/PhysicsSceneQueries.h>
#include <AzFramework/Physics/Common/PhysicsSimulatedBody.h>
#include <AzFramework/Physics/PhysicsScene.h>
#include <AzFramework/Physics/SystemBus.h>

namespace
{
    using EffekseerGem::PhysicsRayHit;
    using EffekseerGem::QuerySweptSegment;
    using EffekseerGem::RayQuery;

    class RecordingRayQuery
    {
    public:
        explicit RecordingRayQuery(bool hit)
            : m_hit(hit)
        {
        }

        RayQuery GetFunction()
        {
            return [this](const AZ::Vector3& origin, const AZ::Vector3& direction, float distance, PhysicsRayHit& outHit)
            {
                m_called = true;
                m_origin = origin;
                m_direction = direction;
                m_distance = distance;
                if (!m_hit)
                {
                    return false;
                }
                outHit.m_position = AZ::Vector3(1.0f, 2.0f, 3.0f);
                outHit.m_normal = AZ::Vector3::CreateAxisZ();
                return true;
            };
        }

        bool m_hit;
        bool m_called = false;
        AZ::Vector3 m_origin = AZ::Vector3::CreateZero();
        AZ::Vector3 m_direction = AZ::Vector3::CreateZero();
        float m_distance = 0.0f;
    };
}

TEST(EffekseerPhysicsCollision, AStationarySweepIsNotACast)
{
    RecordingRayQuery rayQuery(true);
    AZ::Vector3 position = AZ::Vector3::CreateZero();
    AZ::Vector3 normal = AZ::Vector3::CreateZero();

    EXPECT_FALSE(QuerySweptSegment(AZ::Vector3(1.0f, 2.0f, 3.0f), AZ::Vector3(1.0f, 2.0f, 3.0f),
        rayQuery.GetFunction(), position, normal));
    EXPECT_FALSE(rayQuery.m_called);
}

TEST(EffekseerPhysicsCollision, ANonFiniteSweepIsNotACast)
{
    RecordingRayQuery rayQuery(true);
    AZ::Vector3 position = AZ::Vector3::CreateZero();
    AZ::Vector3 normal = AZ::Vector3::CreateZero();

    const AZ::Vector3 nan(
        AZStd::numeric_limits<float>::quiet_NaN(), AZStd::numeric_limits<float>::quiet_NaN(),
        AZStd::numeric_limits<float>::quiet_NaN());
    EXPECT_FALSE(QuerySweptSegment(AZ::Vector3::CreateZero(), nan, rayQuery.GetFunction(), position, normal));
    EXPECT_FALSE(rayQuery.m_called);
}

TEST(EffekseerPhysicsCollision, ASweepBecomesOneRayFromStartToTarget)
{
    RecordingRayQuery rayQuery(false);
    AZ::Vector3 position = AZ::Vector3::CreateZero();
    AZ::Vector3 normal = AZ::Vector3::CreateZero();

    EXPECT_FALSE(QuerySweptSegment(
        AZ::Vector3(0.0f, 0.0f, 5.0f), AZ::Vector3(0.0f, 0.0f, -5.0f), rayQuery.GetFunction(), position, normal));

    EXPECT_TRUE(rayQuery.m_called);
    EXPECT_TRUE(rayQuery.m_origin.IsClose(AZ::Vector3(0.0f, 0.0f, 5.0f)));
    EXPECT_TRUE(rayQuery.m_direction.IsClose(AZ::Vector3(0.0f, 0.0f, -1.0f)));
    EXPECT_NEAR(rayQuery.m_distance, 10.0f, 1e-5f);
}

TEST(EffekseerPhysicsCollision, ADiagonalSweepIsNormalised)
{
    RecordingRayQuery rayQuery(false);
    AZ::Vector3 position = AZ::Vector3::CreateZero();
    AZ::Vector3 normal = AZ::Vector3::CreateZero();

    QuerySweptSegment(
        AZ::Vector3::CreateZero(), AZ::Vector3(1.0f, 1.0f, 1.0f), rayQuery.GetFunction(), position, normal);

    const float unit = 1.0f / AZ::Sqrt(3.0f);
    EXPECT_TRUE(rayQuery.m_direction.IsClose(AZ::Vector3(unit, unit, unit)));
    EXPECT_NEAR(rayQuery.m_distance, AZ::Sqrt(3.0f), 1e-5f);
    EXPECT_TRUE(AZ::IsClose(rayQuery.m_direction.GetLength(), 1.0f, 1e-5f));
}

TEST(EffekseerPhysicsCollision, AHitIsPassedThroughUnchanged)
{
    RecordingRayQuery rayQuery(true);
    AZ::Vector3 position = AZ::Vector3::CreateZero();
    AZ::Vector3 normal = AZ::Vector3::CreateZero();

    ASSERT_TRUE(QuerySweptSegment(
        AZ::Vector3(0.0f, 0.0f, 5.0f), AZ::Vector3(0.0f, 0.0f, 4.0f), rayQuery.GetFunction(), position, normal));
    EXPECT_TRUE(position.IsClose(AZ::Vector3(1.0f, 2.0f, 3.0f)));
    EXPECT_TRUE(normal.IsClose(AZ::Vector3::CreateAxisZ()));
}

TEST(EffekseerPhysicsCollision, NoHitLeavesTheAnswersAlone)
{
    RecordingRayQuery rayQuery(false);
    const AZ::Vector3 untouchedPosition(7.0f, 7.0f, 7.0f);
    const AZ::Vector3 untouchedNormal = AZ::Vector3::CreateAxisX();
    AZ::Vector3 position = untouchedPosition;
    AZ::Vector3 normal = untouchedNormal;

    EXPECT_FALSE(QuerySweptSegment(
        AZ::Vector3::CreateZero(), AZ::Vector3(0.0f, 0.0f, -1.0f), rayQuery.GetFunction(), position, normal));
    EXPECT_TRUE(position.IsClose(untouchedPosition));
    EXPECT_TRUE(normal.IsClose(untouchedNormal));
}

TEST(EffekseerPhysicsCollision, WithoutAPhysicsSceneNothingCollides)
{
    EffekseerGem::PhysicsCollisionHandler handler;
    handler.Connect();

    AZ::Vector3 position = AZ::Vector3::CreateZero();
    AZ::Vector3 normal = AZ::Vector3::CreateZero();
    EXPECT_FALSE(EffekseerGem::EffekseerCollision::Query(
        AZ::Vector3(0.0f, 0.0f, 5.0f), AZ::Vector3(0.0f, 0.0f, -5.0f), position, normal));

    handler.Disconnect();
}

namespace
{
    class FakeSceneInterface : public AzPhysics::SceneInterface
    {
    public:
        static AzPhysics::SceneHandle MakeHandle(AZStd::string_view sceneName)
        {
            return AzPhysics::SceneHandle{ AZ::Crc32(sceneName), static_cast<AzPhysics::SceneIndex>(0) };
        }

        static AZ::Crc32 HandleCrc(const AzPhysics::SceneHandle& handle)
        {
            return AZStd::get<AzPhysics::HandleTypeIndex::Crc>(handle);
        }

        AzPhysics::SceneHandle GetSceneHandle(const AZStd::string& sceneName) override
        {
            if (m_hasDefaultScene && sceneName == AzPhysics::DefaultPhysicsSceneName)
            {
                return MakeHandle(sceneName);
            }
            return AzPhysics::InvalidSceneHandle;
        }

        bool QueryScene(
            AzPhysics::SceneHandle sceneHandle,
            const AzPhysics::SceneQueryRequest* request,
            AzPhysics::SceneQueryHits& result) override
        {
            m_queryCount++;
            m_queriedScene = sceneHandle;
            if (request != nullptr && request->m_requestType == AzPhysics::SceneQueryRequest::RequestType::Raycast)
            {
                m_request = *static_cast<const AzPhysics::RayCastRequest*>(request);
            }
            if (!m_hasHit)
            {
                return false;
            }
            result.m_hits.push_back(m_hit);
            return true;
        }

        AzPhysics::SceneQueryHits QueryScene(
            AzPhysics::SceneHandle sceneHandle, const AzPhysics::SceneQueryRequest* request) override
        {
            AzPhysics::SceneQueryHits hits;
            QueryScene(sceneHandle, request, hits);
            return hits;
        }

        AzPhysics::Scene* GetScene(AzPhysics::SceneHandle) override
        {
            return nullptr;
        }
        void StartSimulation(AzPhysics::SceneHandle, float) override {}
        void FinishSimulation(AzPhysics::SceneHandle) override {}
        void SetEnabled(AzPhysics::SceneHandle, bool) override {}
        bool IsEnabled(AzPhysics::SceneHandle) const override
        {
            return true;
        }
        AzPhysics::SimulatedBodyHandle AddSimulatedBody(AzPhysics::SceneHandle, const AzPhysics::SimulatedBodyConfiguration*) override
        {
            return AzPhysics::InvalidSimulatedBodyHandle;
        }
        AzPhysics::SimulatedBodyHandleList AddSimulatedBodies(
            AzPhysics::SceneHandle, const AzPhysics::SimulatedBodyConfigurationList&) override
        {
            return {};
        }
        AzPhysics::SimulatedBody* GetSimulatedBodyFromHandle(AzPhysics::SceneHandle, AzPhysics::SimulatedBodyHandle) override
        {
            return nullptr;
        }
        AzPhysics::SimulatedBodyList GetSimulatedBodiesFromHandle(
            AzPhysics::SceneHandle, const AzPhysics::SimulatedBodyHandleList&) override
        {
            return {};
        }
        void RemoveSimulatedBody(AzPhysics::SceneHandle, AzPhysics::SimulatedBodyHandle&) override {}
        void RemoveSimulatedBodies(AzPhysics::SceneHandle, AzPhysics::SimulatedBodyHandleList&) override {}
        void EnableSimulationOfBody(AzPhysics::SceneHandle, AzPhysics::SimulatedBodyHandle) override {}
        void DisableSimulationOfBody(AzPhysics::SceneHandle, AzPhysics::SimulatedBodyHandle) override {}
        AzPhysics::JointHandle AddJoint(
            AzPhysics::SceneHandle, const AzPhysics::JointConfiguration*, AzPhysics::SimulatedBodyHandle,
            AzPhysics::SimulatedBodyHandle) override
        {
            return AzPhysics::InvalidJointHandle;
        }
        AzPhysics::Joint* GetJointFromHandle(AzPhysics::SceneHandle, AzPhysics::JointHandle) override
        {
            return nullptr;
        }
        void RemoveJoint(AzPhysics::SceneHandle, AzPhysics::JointHandle) override {}
        AzPhysics::SceneQueryHitsList QuerySceneBatch(AzPhysics::SceneHandle, const AzPhysics::SceneQueryRequests&) override
        {
            return {};
        }
        bool QuerySceneAsync(
            AzPhysics::SceneHandle, AzPhysics::SceneQuery::AsyncRequestId, const AzPhysics::SceneQueryRequest*,
            AzPhysics::SceneQuery::AsyncCallback) override
        {
            return false;
        }
        bool QuerySceneAsyncBatch(
            AzPhysics::SceneHandle, AzPhysics::SceneQuery::AsyncRequestId, const AzPhysics::SceneQueryRequests&,
            AzPhysics::SceneQuery::AsyncBatchCallback) override
        {
            return false;
        }
        void SuppressCollisionEvents(
            AzPhysics::SceneHandle, const AzPhysics::SimulatedBodyHandle&, const AzPhysics::SimulatedBodyHandle&) override
        {
        }
        void UnsuppressCollisionEvents(
            AzPhysics::SceneHandle, const AzPhysics::SimulatedBodyHandle&, const AzPhysics::SimulatedBodyHandle&) override
        {
        }
        void SetGravity(AzPhysics::SceneHandle, const AZ::Vector3&) override {}
        AZ::Vector3 GetGravity(AzPhysics::SceneHandle) const override
        {
            return AZ::Vector3::CreateZero();
        }
        void RegisterSceneConfigurationChangedEventHandler(
            AzPhysics::SceneHandle, AzPhysics::SceneEvents::OnSceneConfigurationChanged::Handler&) override
        {
        }
        void RegisterSimulationBodyAddedHandler(
            AzPhysics::SceneHandle, AzPhysics::SceneEvents::OnSimulationBodyAdded::Handler&) override
        {
        }
        void RegisterSimulationBodyRemovedHandler(
            AzPhysics::SceneHandle, AzPhysics::SceneEvents::OnSimulationBodyRemoved::Handler&) override
        {
        }
        void RegisterSimulationBodySimulationEnabledHandler(
            AzPhysics::SceneHandle, AzPhysics::SceneEvents::OnSimulationBodySimulationEnabled::Handler&) override
        {
        }
        void RegisterSimulationBodySimulationDisabledHandler(
            AzPhysics::SceneHandle, AzPhysics::SceneEvents::OnSimulationBodySimulationDisabled::Handler&) override
        {
        }
        void RegisterSceneSimulationStartHandler(
            AzPhysics::SceneHandle, AzPhysics::SceneEvents::OnSceneSimulationStartHandler&) override
        {
        }
        void RegisterSceneSimulationFinishHandler(
            AzPhysics::SceneHandle, AzPhysics::SceneEvents::OnSceneSimulationFinishHandler&) override
        {
        }
        void RegisterSceneActiveSimulatedBodiesHandler(
            AzPhysics::SceneHandle, AzPhysics::SceneEvents::OnSceneActiveSimulatedBodiesEvent::Handler&) override
        {
        }
        void RegisterSceneCollisionEventHandler(
            AzPhysics::SceneHandle, AzPhysics::SceneEvents::OnSceneCollisionsEvent::Handler&) override
        {
        }
        void RegisterSceneTriggersEventHandler(
            AzPhysics::SceneHandle, AzPhysics::SceneEvents::OnSceneTriggersEvent::Handler&) override
        {
        }
        void RegisterSceneGravityChangedEvent(
            AzPhysics::SceneHandle, AzPhysics::SceneEvents::OnSceneGravityChangedEvent::Handler&) override
        {
        }

        bool m_hasDefaultScene = true;
        bool m_hasHit = true;
        int m_queryCount = 0;
        AzPhysics::SceneHandle m_queriedScene = AzPhysics::InvalidSceneHandle;
        AzPhysics::RayCastRequest m_request;
        AzPhysics::SceneQueryHit m_hit;
    };

    class FakeEditorWorld : public Physics::EditorWorldBus::Handler
    {
    public:
        FakeEditorWorld()
        {
            BusConnect();
        }

        ~FakeEditorWorld() override
        {
            BusDisconnect();
        }

        AzPhysics::SceneHandle GetEditorSceneHandle() const override
        {
            return m_handle;
        }

        AzPhysics::SceneHandle m_handle = AzPhysics::InvalidSceneHandle;
    };

    void FillSurfaceHit(AzPhysics::SceneQueryHit& hit, const AZ::Vector3& position, const AZ::Vector3& normal)
    {
        hit.m_resultFlags =
            AzPhysics::SceneQuery::ResultFlags::Position | AzPhysics::SceneQuery::ResultFlags::Normal;
        hit.m_position = position;
        hit.m_normal = normal;
    }

    class ScopedSceneInterface
    {
    public:
        explicit ScopedSceneInterface(AzPhysics::SceneInterface* sceneInterface)
            : m_sceneInterface(sceneInterface)
        {
            AZ::Interface<AzPhysics::SceneInterface>::Register(sceneInterface);
        }

        ~ScopedSceneInterface()
        {
            AZ::Interface<AzPhysics::SceneInterface>::Unregister(m_sceneInterface);
        }

        AzPhysics::SceneInterface* m_sceneInterface;
    };
}

TEST(EffekseerPhysicsCollision, TheLevelSceneIsAskedWithTheSweepAsARay)
{
    FakeSceneInterface scene;
    FillSurfaceHit(scene.m_hit, AZ::Vector3(0.0f, 0.0f, 1.5f), AZ::Vector3::CreateAxisZ());
    ScopedSceneInterface scoped(&scene);

    EffekseerGem::PhysicsCollisionHandler handler;
    AZ::Vector3 position = AZ::Vector3::CreateZero();
    AZ::Vector3 normal = AZ::Vector3::CreateZero();

    ASSERT_TRUE(handler.QueryCollision(
        AZ::Vector3(0.0f, 0.0f, 5.0f), AZ::Vector3(0.0f, 0.0f, -5.0f), position, normal));

    EXPECT_EQ(scene.m_queryCount, 1);
    EXPECT_TRUE(FakeSceneInterface::HandleCrc(scene.m_queriedScene) == AZ::Crc32(AzPhysics::DefaultPhysicsSceneName));
    EXPECT_TRUE(scene.m_request.m_start.IsClose(AZ::Vector3(0.0f, 0.0f, 5.0f)));
    EXPECT_TRUE(scene.m_request.m_direction.IsClose(AZ::Vector3(0.0f, 0.0f, -1.0f)));
    EXPECT_NEAR(scene.m_request.m_distance, 10.0f, 1e-5f);
    EXPECT_EQ(scene.m_request.m_maxResults, 1u);
    EXPECT_TRUE(position.IsClose(AZ::Vector3(0.0f, 0.0f, 1.5f)));
    EXPECT_TRUE(normal.IsClose(AZ::Vector3::CreateAxisZ()));
}

TEST(EffekseerPhysicsCollision, TheEditorWorldIsAskedWhenNoGameSceneIsRunning)
{
    FakeSceneInterface scene;
    scene.m_hasDefaultScene = false;
    FillSurfaceHit(scene.m_hit, AZ::Vector3(0.0f, 0.0f, 0.0f), AZ::Vector3::CreateAxisZ());
    ScopedSceneInterface scoped(&scene);

    FakeEditorWorld editorWorld;
    editorWorld.m_handle = FakeSceneInterface::MakeHandle(AzPhysics::EditorPhysicsSceneName);

    EffekseerGem::PhysicsCollisionHandler handler;
    AZ::Vector3 position = AZ::Vector3::CreateZero();
    AZ::Vector3 normal = AZ::Vector3::CreateZero();

    ASSERT_TRUE(handler.QueryCollision(
        AZ::Vector3(0.0f, 0.0f, 2.0f), AZ::Vector3(0.0f, 0.0f, -2.0f), position, normal));

    EXPECT_EQ(scene.m_queryCount, 1);
    EXPECT_TRUE(FakeSceneInterface::HandleCrc(scene.m_queriedScene) == AZ::Crc32(AzPhysics::EditorPhysicsSceneName));
}

TEST(EffekseerPhysicsCollision, AHitWithNoPositionOrNormalIsNotACollision)
{
    FakeSceneInterface scene;
    ScopedSceneInterface scoped(&scene);

    EffekseerGem::PhysicsCollisionHandler handler;
    AZ::Vector3 position = AZ::Vector3::CreateZero();
    AZ::Vector3 normal = AZ::Vector3::CreateZero();

    EXPECT_FALSE(handler.QueryCollision(
        AZ::Vector3(0.0f, 0.0f, 5.0f), AZ::Vector3(0.0f, 0.0f, -5.0f), position, normal));
    EXPECT_EQ(scene.m_queryCount, 1);
}

TEST(EffekseerPhysicsCollision, AHandlerAlreadyOnTheBusKeepsIt)
{
    class OtherHandler : public EffekseerGem::EffekseerCollisionRequestBus::Handler
    {
    public:
        OtherHandler()
        {
            BusConnect();
        }

        ~OtherHandler() override
        {
            BusDisconnect();
        }

        bool QueryCollision(
            const AZ::Vector3&, const AZ::Vector3&, AZ::Vector3& outPosition, AZ::Vector3& outNormal) override
        {
            outPosition = AZ::Vector3::CreateZero();
            outNormal = AZ::Vector3::CreateAxisZ();
            return true;
        }
    };

    OtherHandler other;
    EffekseerGem::PhysicsCollisionHandler bridge;
    bridge.Connect();
    EXPECT_FALSE(bridge.IsConnected());

    AZ::Vector3 position = AZ::Vector3::CreateZero();
    AZ::Vector3 normal = AZ::Vector3::CreateZero();
    EXPECT_TRUE(EffekseerGem::EffekseerCollision::Query(
        AZ::Vector3::CreateZero(), AZ::Vector3(0.0f, 0.0f, -1.0f), position, normal));

    bridge.Disconnect();
}

TEST(EffekseerPhysicsCollision, AnOptedOutInstanceIsNotQueried)
{
    const AZStd::vector<EffekseerGem::CollisionGateEntry> gate = { { 5, false } };
    EXPECT_FALSE(EffekseerGem::ShouldQueryCollisionForHandle(5, gate));
}

TEST(EffekseerPhysicsCollision, AnOptedInInstanceIsQueried)
{
    const AZStd::vector<EffekseerGem::CollisionGateEntry> gate = { { 5, true } };
    EXPECT_TRUE(EffekseerGem::ShouldQueryCollisionForHandle(5, gate));
}

TEST(EffekseerPhysicsCollision, AnUnknownHandleIsQueried)
{
    const AZStd::vector<EffekseerGem::CollisionGateEntry> gate = { { 5, false } };
    EXPECT_TRUE(EffekseerGem::ShouldQueryCollisionForHandle(9, gate));
}

TEST(EffekseerPhysicsCollision, AnEmptyGateIsQueried)
{
    EXPECT_TRUE(EffekseerGem::ShouldQueryCollisionForHandle(5, {}));
}

TEST(EffekseerPhysicsCollision, PlayParamsDefaultToNotColliding)
{
    EXPECT_FALSE(EffekseerGem::EffectPlayParams().m_collideWithWorld);
}
