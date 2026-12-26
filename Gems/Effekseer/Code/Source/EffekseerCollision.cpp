/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <Effekseer/EffekseerBus.h>

namespace EffekseerGem
{
    namespace EffekseerCollision
    {
        bool Query(
            const AZ::Vector3& start, const AZ::Vector3& end, AZ::Vector3& outPosition, AZ::Vector3& outNormal)
        {
            bool hit = false;
            EffekseerCollisionRequestBus::BroadcastResult(
                hit,
                &EffekseerCollisionRequests::QueryCollision,
                start,
                end,
                outPosition,
                outNormal);
            return hit;
        }
    }
}
