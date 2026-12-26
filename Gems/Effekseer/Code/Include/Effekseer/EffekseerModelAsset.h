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
    class EffekseerModelAsset final : public AZ::Data::AssetData
    {
    public:
        AZ_CLASS_ALLOCATOR(EffekseerModelAsset, AZ::SystemAllocator);
        AZ_RTTI(EffekseerModelAsset, EffekseerModelAssetTypeId, AZ::Data::AssetData);

        static constexpr const char* DisplayName = "Effekseer Model";

        static constexpr AZ::u32 AssetSubId = 0;

        static constexpr const char* Extension = "efkmodel";

        static void Reflect(AZ::ReflectContext* context);

        EffekseerModelAsset() = default;
        ~EffekseerModelAsset() override = default;

        AZStd::vector<AZ::u8> m_modelData;

        AZStd::string m_sourcePath;

        AZ::u32 m_vertexCount = 0;
        AZ::u32 m_faceCount = 0;
        AZ::u32 m_frameCount = 0;
        AZ::u32 m_formatVersion = 0;
    };
}
