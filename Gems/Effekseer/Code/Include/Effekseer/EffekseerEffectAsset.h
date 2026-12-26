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
    class EffekseerEffectAsset final : public AZ::Data::AssetData
    {
    public:
        AZ_CLASS_ALLOCATOR(EffekseerEffectAsset, AZ::SystemAllocator);
        AZ_RTTI(EffekseerEffectAsset, EffekseerEffectAssetTypeId, AZ::Data::AssetData);

        static constexpr const char* DisplayName = "Effekseer Effect";

        static constexpr AZ::u32 AssetSubId = 0;

        static void Reflect(AZ::ReflectContext* context);

        EffekseerEffectAsset() = default;
        ~EffekseerEffectAsset() override = default;

        struct Dependency
        {
            AZ_TYPE_INFO(Dependency, "{3112BF24-FE1E-4F10-9EC6-5CB1EEB585A9}");

            AZStd::string m_reference;

            AZStd::string m_sourcePath;

            AZStd::string m_kind;
        };

        AZStd::vector<AZ::u8> m_effectData;

        AZStd::string m_sourcePath;

        AZStd::vector<Dependency> m_dependencies;

        AZ::s32 m_designerLoopStartFrame = -1;
        AZ::s32 m_designerLoopEndFrame = -1;
        bool m_designerLoop = false;

        AZStd::string_view ResolveDependency(AZStd::string_view reference) const;

        AZStd::vector<const Dependency*> GetDependenciesOfKind(AZStd::string_view kind) const;
    };
}
