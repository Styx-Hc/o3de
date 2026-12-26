/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#pragma once

#include <AzCore/base.h>
#include <AzCore/std/string/string.h>

namespace EffekseerGem
{
    struct EfkWaveSummary
    {
        AZ::u32 m_channelCount = 0;
        AZ::u32 m_sampleRate = 0;
        AZ::u32 m_bitsPerSample = 0;
        AZ::u32 m_frameCount = 0;
        bool m_isFloat = false;
    };

    bool ParseWavHeader(const AZ::u8* data, size_t size, EfkWaveSummary& outSummary, AZStd::string& outError);
}
