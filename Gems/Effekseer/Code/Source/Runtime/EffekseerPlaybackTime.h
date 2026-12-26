/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#pragma once

namespace EffekseerGem
{
    struct EffekseerInstancePlaybackTime
    {
        float m_playbackSeconds = 0.0f;
    };

    inline float AdvancePlaybackTime(
        float currentSeconds, float simulationDelta, float speed, bool paused, bool stopped)
    {
        if (paused || stopped)
        {
            return currentSeconds;
        }
        const float effectiveSpeed = speed > 0.0f ? speed : 0.0f;
        return currentSeconds + simulationDelta * effectiveSpeed;
    }
}
