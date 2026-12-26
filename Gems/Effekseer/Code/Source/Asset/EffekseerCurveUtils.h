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
    struct EfkCurveSummary
    {
        AZ::u32 m_controlPointCount = 0;
        AZ::u32 m_order = 0;
        AZ::u32 m_dimension = 0;
        float m_length = 0.0f;
    };

    bool ParseEfkCurve(const AZ::u8* data, size_t size, EfkCurveSummary& outSummary, AZStd::string& outError);
}
