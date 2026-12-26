/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#pragma once

#include <AzCore/base.h>
#include <AzCore/std/containers/vector.h>
#include <AzCore/std/string/string.h>

namespace EffekseerGem
{
    struct DecodedWave
    {
        AZStd::vector<float> m_samples;
        AZ::u32 m_channels = 0;
        AZ::u32 m_sampleRate = 0;
        AZ::u32 m_frameCount = 0;
    };

    bool DecodeWav(const AZ::u8* data, size_t size, DecodedWave& outWave, AZStd::string& outError);
}
