/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#pragma once

#include <AzCore/Math/Vector3.h>
#include <AzCore/std/containers/vector.h>
#include <AzCore/std/functional.h>

#include <Effekseer/EffekseerBus.h>

namespace EffekseerGem
{
    struct PhysicsRayHit
    {
        AZ::Vector3 m_position = AZ::Vector3::CreateZero();
        AZ::Vector3 m_normal = AZ::Vector3::CreateZero();
    };

    using RayQuery = AZStd::function<
        bool(const AZ::Vector3& origin, const AZ::Vector3& unitDirection, float distance, PhysicsRayHit& outHit)>;

    bool QuerySweptSegment(
        const AZ::Vector3& start,
        const AZ::Vector3& end,
        const RayQuery& rayQuery,
        AZ::Vector3& outPosition,
        AZ::Vector3& outNormal);

    class PhysicsCollisionHandler final : public EffekseerCollisionRequestBus::Handler
    {
    public:
        void Connect();
        void Disconnect();

        bool IsConnected() const
        {
            return m_connected;
        }

        bool QueryCollision(
            const AZ::Vector3& start, const AZ::Vector3& end, AZ::Vector3& outPosition, AZ::Vector3& outNormal) override;

    private:
        bool m_connected = false;
    };

    struct CollisionGateEntry
    {
        int32_t m_managerHandle = -1;
        bool m_collideWithWorld = true;
    };

    bool ShouldQueryCollisionForHandle(int32_t updatingHandle, const AZStd::vector<CollisionGateEntry>& gate);
}
