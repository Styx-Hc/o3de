/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#pragma once

#include <AzCore/Asset/AssetCommon.h>
#include <AzCore/std/containers/vector.h>
#include <AzCore/std/string/string.h>

#include <Effekseer/EffekseerTypeIds.h>

namespace EffekseerGem
{
    class EffekseerCurveAsset final : public AZ::Data::AssetData
    {
    public:
        AZ_CLASS_ALLOCATOR(EffekseerCurveAsset, AZ::SystemAllocator);
        AZ_RTTI(EffekseerCurveAsset, EffekseerCurveAssetTypeId, AZ::Data::AssetData);

        static constexpr const char* DisplayName = "Effekseer Curve";

        static constexpr AZ::u32 AssetSubId = 0;

        static constexpr const char* Extension = "efkcurve";

        static void Reflect(AZ::ReflectContext* context);

        EffekseerCurveAsset() = default;
        ~EffekseerCurveAsset() override = default;

        AZStd::vector<AZ::u8> m_curveData;

        AZStd::string m_sourcePath;

        AZ::u32 m_controlPointCount = 0;
        AZ::u32 m_order = 0;
        AZ::u32 m_dimension = 0;
        float m_length = 0.0f;
    };
}
