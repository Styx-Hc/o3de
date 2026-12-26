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
    class AtomModelLoader final : public Effekseer::ModelLoader
    {
    public:
        explicit AtomModelLoader(Effekseer::Backend::GraphicsDeviceRef graphicsDevice);

        void SetEffectAsset(const AZ::Data::Asset<EffekseerEffectAsset>& effectAsset);
        void ClearEffectAsset();

        using Effekseer::ModelLoader::Load;

        Effekseer::ModelRef Load(const char16_t* path) override;

        Effekseer::ModelRef Load(const void* data, int32_t size) override;

        void Unload(Effekseer::ModelRef data) override;

        void ClearCache();

    private:
        Effekseer::ModelRef CreateModel(const void* data, int32_t size, const char* description);

        Effekseer::Backend::GraphicsDeviceRef m_graphicsDevice;
        AZ::Data::Asset<EffekseerEffectAsset> m_effectAsset;
        AZStd::unordered_map<AZStd::string, Effekseer::ModelRef> m_cache;
    };
}
