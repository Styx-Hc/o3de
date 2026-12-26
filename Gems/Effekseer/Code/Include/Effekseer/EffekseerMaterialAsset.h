/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#pragma once

#include <AzCore/Asset/AssetCommon.h>
#include <AzCore/std/containers/array.h>
#include <AzCore/std/containers/vector.h>
#include <AzCore/std/string/string.h>

#include <Effekseer/EffekseerTypeIds.h>

namespace EffekseerGem
{
    class EffekseerMaterialAsset final : public AZ::Data::AssetData
    {
    public:
        AZ_CLASS_ALLOCATOR(EffekseerMaterialAsset, AZ::SystemAllocator);
        AZ_RTTI(EffekseerMaterialAsset, EffekseerMaterialAssetTypeId, AZ::Data::AssetData);

        static constexpr const char* DisplayName = "Effekseer Material";

        static constexpr AZ::u32 AssetSubId = 0;

        static void Reflect(AZ::ReflectContext* context);

        EffekseerMaterialAsset() = default;
        ~EffekseerMaterialAsset() override = default;

        struct TextureSlot
        {
            AZ_TYPE_INFO(TextureSlot, "{7B3A8E21-4C5D-4E6F-9A0B-1C2D3E4F5A6B}");

            AZStd::string m_name;

            AZ::u32 m_index = 0;

            AZ::u32 m_wrap = 0;
        };

        struct UniformSlot
        {
            AZ_TYPE_INFO(UniformSlot, "{9D4E5F60-7A8B-4C1D-8E2F-3A4B5C6D7E8F}");

            AZStd::string m_name;

            AZ::u32 m_type = 0;

            AZStd::array<float, 4> m_defaults = { 0.0f, 0.0f, 0.0f, 0.0f };
        };

        AZStd::string m_sourcePath;

        AZStd::string m_shaderPath;

        AZStd::string m_refractionShaderPath;

        AZ::u32 m_shadingModel = 0;
        AZ::u32 m_customData1Count = 0;
        AZ::u32 m_customData2Count = 0;
        bool m_hasNormal = false;
        bool m_hasRefraction = false;

        AZStd::vector<TextureSlot> m_textures;
        AZStd::vector<UniformSlot> m_uniforms;

        AZStd::vector<AZStd::string> m_gradientNames;

        bool m_isSimpleVertex = false;

        bool m_supported = false;
        AZStd::string m_unsupportedReason;
    };
}
