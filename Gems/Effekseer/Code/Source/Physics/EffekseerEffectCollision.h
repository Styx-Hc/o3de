/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#pragma once

#include <AzCore/std/containers/vector.h>
#include <AzCore/std/string/string.h>

namespace EffekseerGem
{
    struct SceneCollisionPatch
    {
        AZStd::vector<AZ::u8> m_data;
        AZ::u32 m_nodeCount = 0;
        AZ::u32 m_nodesEnabled = 0;
    };

    bool EnableSceneCollision(const void* data, size_t size, SceneCollisionPatch& outPatch, AZStd::string& outError);
}
