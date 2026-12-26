/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#pragma once

#include <Effekseer/EffekseerBus.h>
#include <Effekseer/EffekseerEffectAsset.h>

#include <AzCore/std/containers/unordered_map.h>
#include <AzCore/std/string/string.h>

#include <Effekseer.h>

namespace EffekseerGem
{
    class AtomTextureLoader final : public Effekseer::TextureLoader
    {
    public:
        void SetEffectAsset(const AZ::Data::Asset<EffekseerEffectAsset>& effectAsset);

        void ClearEffectAsset();

        using Effekseer::TextureLoader::Load;
        Effekseer::TextureRef Load(const char16_t* path, Effekseer::TextureType textureType) override;
        void Unload(Effekseer::TextureRef texture) override;

    private:
        AZ::Data::Asset<EffekseerEffectAsset> m_effectAsset;
        AZStd::unordered_map<AZStd::string, Effekseer::TextureRef> m_cache;
    };
}
