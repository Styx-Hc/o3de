/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <Physics/EffekseerPhysicsCollision.h>

#include <EffekseerInternal.h>

#include <AzCore/Interface/Interface.h>
#include <AzCore/Settings/SettingsRegistry.h>

#include <AzFramework/Physics/Common/PhysicsSceneQueries.h>
#include <AzFramework/Physics/PhysicsScene.h>
#include <AzFramework/Physics/SystemBus.h>

namespace EffekseerGem
{
    namespace
    {
        constexpr float MinSweepDistance = 1e-4f;

        constexpr const char* EnabledSettingsKey = "/O3DE/Gems/Effekseer/PhysicsCollision";

        AzPhysics::SceneHandle ResolveSceneHandle(AzPhysics::SceneInterface& sceneInterface)
        {
            const AzPhysics::SceneHandle sceneHandle =
                sceneInterface.GetSceneHandle(AzPhysics::DefaultPhysicsSceneName);
            if (sceneHandle != AzPhysics::InvalidSceneHandle)
            {
                return sceneHandle;
            }

            AzPhysics::SceneHandle editorSceneHandle = AzPhysics::InvalidSceneHandle;
            Physics::EditorWorldBus::BroadcastResult(
                editorSceneHandle, &Physics::EditorWorldRequests::GetEditorSceneHandle);
            return editorSceneHandle;
        }

        bool QueryWorldRay(
            const AZ::Vector3& origin, const AZ::Vector3& direction, float distance, PhysicsRayHit& outHit)
        {
            AzPhysics::SceneInterface* sceneInterface = AZ::Interface<AzPhysics::SceneInterface>::Get();
            if (sceneInterface == nullptr)
            {
                return false;
            }

            const AzPhysics::SceneHandle sceneHandle = ResolveSceneHandle(*sceneInterface);
            if (sceneHandle == AzPhysics::InvalidSceneHandle)
            {
                return false;
            }

            AzPhysics::RayCastRequest request;
            request.m_start = origin;
            request.m_direction = direction;
            request.m_distance = distance;
            request.m_maxResults = 1;
            request.m_hitFlags = AzPhysics::SceneQuery::HitFlags::Position | AzPhysics::SceneQuery::HitFlags::Normal;

            AzPhysics::SceneQueryHits hits;
            if (!sceneInterface->QueryScene(sceneHandle, &request, hits))
            {
                return false;
            }

            for (const AzPhysics::SceneQueryHit& hit : hits.m_hits)
            {
                if (hit.IsValid())
                {
                    outHit.m_position = hit.m_position;
                    outHit.m_normal = hit.m_normal;
                    return true;
                }
            }
            return false;
        }
    }

    bool QuerySweptSegment(
        const AZ::Vector3& start,
        const AZ::Vector3& end,
        const RayQuery& rayQuery,
        AZ::Vector3& outPosition,
        AZ::Vector3& outNormal)
    {
        const AZ::Vector3 delta = end - start;
        const float distance = delta.GetLength();
        if (!delta.IsFinite() || distance < MinSweepDistance)
        {
            return false;
        }

        PhysicsRayHit hit;
        if (!rayQuery(start, delta / distance, distance, hit))
        {
            return false;
        }

        outPosition = hit.m_position;
        outNormal = hit.m_normal;
        return true;
    }

    void PhysicsCollisionHandler::Connect()
    {
        if (m_connected)
        {
            return;
        }

        bool enabled = true;
        if (AZ::SettingsRegistryInterface* settings = AZ::SettingsRegistry::Get())
        {
            settings->Get(enabled, EnabledSettingsKey);
        }
        if (!enabled)
        {
            return;
        }

        if (EffekseerCollisionRequestBus::HasHandlers())
        {
            AZ_Info(LogWindow,
                "Something already answers EffekseerCollisionRequestBus; the physics collision bridge stays out "
                "of its way.");
            return;
        }

        BusConnect();
        m_connected = true;
    }

    void PhysicsCollisionHandler::Disconnect()
    {
        if (m_connected)
        {
            BusDisconnect();
            m_connected = false;
        }
    }

    bool PhysicsCollisionHandler::QueryCollision(
        const AZ::Vector3& start, const AZ::Vector3& end, AZ::Vector3& outPosition, AZ::Vector3& outNormal)
    {
        return QuerySweptSegment(
            start,
            end,
            [](const AZ::Vector3& origin, const AZ::Vector3& direction, float distance, PhysicsRayHit& outHit)
            {
                return QueryWorldRay(origin, direction, distance, outHit);
            },
            outPosition,
            outNormal);
    }

    bool ShouldQueryCollisionForHandle(int32_t updatingHandle, const AZStd::vector<CollisionGateEntry>& gate)
    {
        for (const CollisionGateEntry& entry : gate)
        {
            if (entry.m_managerHandle == updatingHandle)
            {
                return entry.m_collideWithWorld;
            }
        }
        return true;
    }
}
