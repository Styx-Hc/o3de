/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <AzTest/AzTest.h>

#include <AzCore/Debug/Trace.h>
#include <AzCore/Interface/Interface.h>
#include <AzCore/Math/MathUtils.h>
#include <AzCore/std/limits.h>
#include <AzCore/std/smart_ptr/make_shared.h>

#include <AzFramework/Physics/Common/PhysicsSceneQueries.h>
#include <AzFramework/Physics/Configuration/SceneConfiguration.h>
#include <AzFramework/Physics/Configuration/StaticRigidBodyConfiguration.h>
#include <AzFramework/Physics/PhysicsScene.h>
#include <AzFramework/Physics/PhysicsSystem.h>
#include <AzFramework/Physics/Shape.h>
#include <AzFramework/Physics/ShapeConfiguration.h>
#include <AzFramework/Physics/SystemBus.h>

#include <Physics/EffekseerPhysicsCollision.h>

namespace EffekseerGem
{
    namespace
    {
        constexpr float GroundHeight = 1.0f;
        constexpr float Tolerance = 1e-3f;

        class EditorWorldHandler final : public Physics::EditorWorldBus::Handler
        {
        public:
            explicit EditorWorldHandler(const AzPhysics::SceneHandle& handle)
                : m_handle(handle)
            {
                BusConnect();
            }

            ~EditorWorldHandler() override
            {
                BusDisconnect();
            }

            AzPhysics::SceneHandle GetEditorSceneHandle() const override
            {
                return m_handle;
            }

            AzPhysics::SceneHandle m_handle;
        };
    }

    class PhysXCollisionFixture : public ::testing::Test
    {
    protected:
        void SetUp() override
        {
            AzPhysics::SystemInterface* system = AZ::Interface<AzPhysics::SystemInterface>::Get();
            ASSERT_NE(system, nullptr);

            AzPhysics::SceneConfiguration sceneConfig;
            sceneConfig.m_sceneName = AzPhysics::DefaultPhysicsSceneName;
            m_sceneHandle = system->AddScene(sceneConfig);
            ASSERT_TRUE(m_sceneHandle != AzPhysics::InvalidSceneHandle);
        }

        void TearDown() override
        {
            if (AzPhysics::SystemInterface* system = AZ::Interface<AzPhysics::SystemInterface>::Get())
            {
                system->RemoveScene(m_sceneHandle);
            }
            m_sceneHandle = AzPhysics::InvalidSceneHandle;
        }

        AzPhysics::SimulatedBodyHandle AddStaticBox(
            const AZ::Vector3& position,
            const AZ::Vector3& dimensions,
            const AZ::Quaternion& orientation = AZ::Quaternion::CreateIdentity(),
            bool isTrigger = false,
            bool isInSceneQueries = true)
        {
            AzPhysics::SceneInterface* sceneInterface = AZ::Interface<AzPhysics::SceneInterface>::Get();
            EXPECT_NE(sceneInterface, nullptr);

            auto colliderConfig = AZStd::make_shared<Physics::ColliderConfiguration>();
            colliderConfig->m_isTrigger = isTrigger;
            colliderConfig->m_isInSceneQueries = isInSceneQueries;

            AzPhysics::StaticRigidBodyConfiguration bodyConfig;
            bodyConfig.m_position = position;
            bodyConfig.m_orientation = orientation;
            bodyConfig.m_colliderAndShapeData = AzPhysics::ShapeColliderPair(
                colliderConfig, AZStd::make_shared<Physics::BoxShapeConfiguration>(dimensions));

            const AzPhysics::SimulatedBodyHandle handle = sceneInterface->AddSimulatedBody(m_sceneHandle, &bodyConfig);
            EXPECT_TRUE(handle != AzPhysics::InvalidSimulatedBodyHandle);
            return handle;
        }

        AzPhysics::SimulatedBodyHandle AddGround(
            bool isTrigger = false,
            bool isInSceneQueries = true,
            const AZ::Quaternion& orientation = AZ::Quaternion::CreateIdentity())
        {
            return AddStaticBox(
                AZ::Vector3::CreateZero(), AZ::Vector3(10.0f, 10.0f, 2.0f * GroundHeight), orientation, isTrigger,
                isInSceneQueries);
        }

        bool Query(const AZ::Vector3& start, const AZ::Vector3& end)
        {
            PhysicsCollisionHandler handler;
            m_position = AZ::Vector3::CreateZero();
            m_normal = AZ::Vector3::CreateZero();
            return handler.QueryCollision(start, end, m_position, m_normal);
        }

        AzPhysics::SceneHandle m_sceneHandle = AzPhysics::InvalidSceneHandle;
        AZ::Vector3 m_position = AZ::Vector3::CreateZero();
        AZ::Vector3 m_normal = AZ::Vector3::CreateZero();
    };

    TEST_F(PhysXCollisionFixture, AParticleFallingOnAColliderHitsItsTopSurface)
    {
        AddGround();

        ASSERT_TRUE(Query(AZ::Vector3(0.0f, 0.0f, 5.0f), AZ::Vector3(0.0f, 0.0f, -5.0f)));
        EXPECT_NEAR(m_position.GetZ(), GroundHeight, Tolerance);
        EXPECT_TRUE(m_normal.IsClose(AZ::Vector3::CreateAxisZ(), 1e-2f));
    }

    TEST_F(PhysXCollisionFixture, ASweepThatMissesTheColliderHitsNothing)
    {
        AddGround();

        EXPECT_FALSE(Query(AZ::Vector3(50.0f, 0.0f, 5.0f), AZ::Vector3(50.0f, 0.0f, -5.0f)));
    }

    TEST_F(PhysXCollisionFixture, AStationaryParticleIsNotQueriedEvenInsideACollider)
    {
        AddGround();

        EXPECT_FALSE(Query(AZ::Vector3::CreateZero(), AZ::Vector3::CreateZero()));
    }

    TEST_F(PhysXCollisionFixture, ANonFiniteSweepHitsNothing)
    {
        AddGround();

        const float nan = AZStd::numeric_limits<float>::quiet_NaN();
        EXPECT_FALSE(Query(AZ::Vector3(0.0f, 0.0f, 5.0f), AZ::Vector3(nan, 0.0f, -5.0f)));
        EXPECT_FALSE(Query(AZ::Vector3::CreateZero(), AZ::Vector3::CreateOne() * AZStd::numeric_limits<float>::infinity()));
    }

    TEST_F(PhysXCollisionFixture, ASweepStartingInsideAColliderIsAnsweredAtItsStart)
    {
        AddGround();

        ASSERT_TRUE(Query(AZ::Vector3::CreateZero(), AZ::Vector3(0.0f, 0.0f, -5.0f)));

        AZ_TracePrintf(
            "Effekseer",
            "a sweep starting inside a collider reported (%.3f, %.3f, %.3f) normal (%.3f, %.3f, %.3f)",
            m_position.GetX(), m_position.GetY(), m_position.GetZ(), m_normal.GetX(), m_normal.GetY(), m_normal.GetZ());

        EXPECT_TRUE(m_position.IsClose(AZ::Vector3::CreateZero(), Tolerance));
        EXPECT_NEAR(m_normal.GetLength(), 1.0f, 1e-2f);

        EXPECT_LT(m_normal.Dot(AZ::Vector3(0.0f, 0.0f, -1.0f)), 0.0f);
    }

    TEST_F(PhysXCollisionFixture, ASweepExactlyAlongTheSurfaceIsRecordedAsTheBackendAnswers)
    {
        AddGround();

        const bool hit = Query(AZ::Vector3(0.0f, 0.0f, GroundHeight), AZ::Vector3(4.0f, 0.0f, GroundHeight));
        AZ_TracePrintf(
            "Effekseer",
            "a sweep along the surface reported hit=%d at (%.3f, %.3f, %.3f) normal (%.3f, %.3f, %.3f)",
            hit ? 1 : 0, m_position.GetX(), m_position.GetY(), m_position.GetZ(), m_normal.GetX(), m_normal.GetY(),
            m_normal.GetZ());

        if (hit)
        {
            EXPECT_NEAR(m_position.GetZ(), GroundHeight, Tolerance);
            EXPECT_NEAR(m_normal.GetLength(), 1.0f, 1e-2f);
        }
    }

    TEST_F(PhysXCollisionFixture, ARotatedColliderReportsItsOwnSurfaceNormal)
    {
        const AZ::Quaternion rotation = AZ::Quaternion::CreateRotationY(AZ::Constants::QuarterPi);
        AddGround(false, true, rotation);

        ASSERT_TRUE(Query(AZ::Vector3(0.0f, 0.0f, 5.0f), AZ::Vector3(0.0f, 0.0f, -5.0f)));

        const AZ::Vector3 expectedNormal = rotation.TransformVector(AZ::Vector3::CreateAxisZ());
        EXPECT_TRUE(m_normal.IsClose(expectedNormal, 1e-2f));
        EXPECT_FALSE(m_normal.IsClose(AZ::Vector3::CreateAxisZ(), 1e-2f));
    }

    TEST_F(PhysXCollisionFixture, ATriggerColliderStopsParticlesToo)
    {
        AddGround(true);

        EXPECT_TRUE(Query(AZ::Vector3(0.0f, 0.0f, 5.0f), AZ::Vector3(0.0f, 0.0f, -5.0f)));
    }

    TEST_F(PhysXCollisionFixture, AColliderThatOptsOutOfQueriesIsInvisibleToParticles)
    {
        AddGround(false, false);

        EXPECT_FALSE(Query(AZ::Vector3(0.0f, 0.0f, 5.0f), AZ::Vector3(0.0f, 0.0f, -5.0f)));
    }

    TEST_F(PhysXCollisionFixture, TheNearestSurfaceIsTheOneReported)
    {
        AddGround();
        AddStaticBox(AZ::Vector3(0.0f, 0.0f, 4.0f), AZ::Vector3(4.0f, 4.0f, 1.0f));

        ASSERT_TRUE(Query(AZ::Vector3(0.0f, 0.0f, 8.0f), AZ::Vector3(0.0f, 0.0f, -8.0f)));
        EXPECT_NEAR(m_position.GetZ(), 4.5f, Tolerance);
    }

    TEST_F(PhysXCollisionFixture, WithNoSceneNothingCollides)
    {
        AddGround();

        AzPhysics::SystemInterface* system = AZ::Interface<AzPhysics::SystemInterface>::Get();
        ASSERT_NE(system, nullptr);
        system->RemoveScene(m_sceneHandle);
        m_sceneHandle = AzPhysics::InvalidSceneHandle;

        EXPECT_FALSE(Query(AZ::Vector3(0.0f, 0.0f, 5.0f), AZ::Vector3(0.0f, 0.0f, -5.0f)));
    }

    TEST_F(PhysXCollisionFixture, AVeryLongSweepStillFindsTheCollider)
    {
        AddGround();

        ASSERT_TRUE(Query(AZ::Vector3(0.0f, 0.0f, 5000.0f), AZ::Vector3(0.0f, 0.0f, -5000.0f)));
        EXPECT_NEAR(m_position.GetZ(), GroundHeight, 1e-2f);
    }

    TEST_F(PhysXCollisionFixture, TheGameSceneWinsWhenTheEditorWorldAlsoExists)
    {
        AzPhysics::SystemInterface* system = AZ::Interface<AzPhysics::SystemInterface>::Get();
        ASSERT_NE(system, nullptr);

        AzPhysics::SceneConfiguration editorConfig;
        editorConfig.m_sceneName = AzPhysics::EditorPhysicsSceneName;
        const AzPhysics::SceneHandle editorScene = system->AddScene(editorConfig);
        ASSERT_TRUE(editorScene != AzPhysics::InvalidSceneHandle);

        AzPhysics::SceneInterface* sceneInterface = AZ::Interface<AzPhysics::SceneInterface>::Get();
        AzPhysics::StaticRigidBodyConfiguration bodyConfig;
        bodyConfig.m_position = AZ::Vector3(0.0f, 0.0f, 3.0f);
        bodyConfig.m_colliderAndShapeData = AzPhysics::ShapeColliderPair(
            AZStd::make_shared<Physics::ColliderConfiguration>(),
            AZStd::make_shared<Physics::BoxShapeConfiguration>(AZ::Vector3(10.0f, 10.0f, 2.0f)));
        ASSERT_TRUE(
            sceneInterface->AddSimulatedBody(editorScene, &bodyConfig) != AzPhysics::InvalidSimulatedBodyHandle);

        AddGround();

        {
            EditorWorldHandler editorWorld(editorScene);
            ASSERT_TRUE(Query(AZ::Vector3(0.0f, 0.0f, 8.0f), AZ::Vector3(0.0f, 0.0f, -8.0f)));
            EXPECT_NEAR(m_position.GetZ(), GroundHeight, Tolerance);
        }

        system->RemoveScene(editorScene);
    }

    TEST_F(PhysXCollisionFixture, TheEditorWorldIsAskedWhenNoGameSceneExists)
    {
        AzPhysics::SystemInterface* system = AZ::Interface<AzPhysics::SystemInterface>::Get();
        ASSERT_NE(system, nullptr);

        system->RemoveScene(m_sceneHandle);
        m_sceneHandle = AzPhysics::InvalidSceneHandle;

        AzPhysics::SceneConfiguration editorConfig;
        editorConfig.m_sceneName = AzPhysics::EditorPhysicsSceneName;
        const AzPhysics::SceneHandle editorScene = system->AddScene(editorConfig);
        ASSERT_TRUE(editorScene != AzPhysics::InvalidSceneHandle);

        AzPhysics::SceneInterface* sceneInterface = AZ::Interface<AzPhysics::SceneInterface>::Get();
        AzPhysics::StaticRigidBodyConfiguration bodyConfig;
        bodyConfig.m_colliderAndShapeData = AzPhysics::ShapeColliderPair(
            AZStd::make_shared<Physics::ColliderConfiguration>(),
            AZStd::make_shared<Physics::BoxShapeConfiguration>(AZ::Vector3(10.0f, 10.0f, 2.0f)));
        ASSERT_TRUE(
            sceneInterface->AddSimulatedBody(editorScene, &bodyConfig) != AzPhysics::InvalidSimulatedBodyHandle);

        {
            EditorWorldHandler editorWorld(editorScene);
            ASSERT_TRUE(Query(AZ::Vector3(0.0f, 0.0f, 5.0f), AZ::Vector3(0.0f, 0.0f, -5.0f)));
            EXPECT_NEAR(m_position.GetZ(), GroundHeight, Tolerance);
        }

        system->RemoveScene(editorScene);
    }
}
