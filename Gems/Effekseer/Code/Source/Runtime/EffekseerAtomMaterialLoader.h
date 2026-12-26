/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#pragma once

#include <AzCore/Asset/AssetCommon.h>
#include <AzCore/std/containers/unordered_map.h>
#include <AzCore/std/string/string.h>

#include <Effekseer.h>
#include <Effekseer/EffekseerEffectAsset.h>

namespace EffekseerGem
{
    namespace Rendering
    {
        class AtomShader;
    }

    class AtomMaterialLoader final : public Effekseer::MaterialLoader
    {
    public:
        AtomMaterialLoader() = default;
        ~AtomMaterialLoader() override;

        void SetEffectAsset(const AZ::Data::Asset<EffekseerEffectAsset>& effectAsset);
        void ClearEffectAsset();

        using Effekseer::MaterialLoader::Load;

        Effekseer::MaterialRef Load(const char16_t* path) override;

        void Unload(Effekseer::MaterialRef data) override;

        void ClearCache();

        bool IsFallbackOnly() const
        {
            return true;
        }

    private:
        AZ::Data::Asset<EffekseerEffectAsset> m_effectAsset;
        AZStd::unordered_map<AZStd::string, Effekseer::MaterialRef> m_cache;
        AZStd::unordered_map<Effekseer::Material*, AZStd::vector<Rendering::AtomShader*>> m_shaders;
    };
}
