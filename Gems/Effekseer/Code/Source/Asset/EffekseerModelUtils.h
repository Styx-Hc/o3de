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
    struct EfkModelSummary
    {
        AZ::s32 m_formatVersion = -1;
        AZ::s32 m_frameCount = 0;
        AZ::s32 m_vertexCount = 0;
        AZ::s32 m_faceCount = 0;
    };

    bool ParseEfkModel(const void* data, size_t size, EfkModelSummary& outSummary, AZStd::string& outError);
}
