/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <Asset/EffekseerCurveUtils.h>

#include <Effekseer.h>

#include <limits>

namespace EffekseerGem
{
    bool ParseEfkCurve(const AZ::u8* data, size_t size, EfkCurveSummary& outSummary, AZStd::string& outError)
    {
        outSummary = {};
        outError.clear();

        if (data == nullptr || size == 0)
        {
            outError = "the file is empty";
            return false;
        }

        if (size > static_cast<size_t>(std::numeric_limits<int32_t>::max()))
        {
            outError = "the file is larger than a curve can be";
            return false;
        }

        Effekseer::CurveLoader loader(nullptr);
        Effekseer::CurveRef curve = loader.Load(data, static_cast<int32_t>(size));
        if (curve == nullptr || !curve->GetIsValid())
        {
            outError =
                "Effekseer rejected the curve data (malformed, truncated, or written by an incompatible "
                "Effekseer version)";
            return false;
        }

        outSummary.m_controlPointCount = static_cast<AZ::u32>(curve->GetControllPointCount());
        outSummary.m_order = static_cast<AZ::u32>(curve->GetOrder());
        outSummary.m_dimension = static_cast<AZ::u32>(curve->GetDimension());
        outSummary.m_length = curve->GetLength();
        return true;
    }
}
