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
    class AtomCurveLoader final : public Effekseer::CurveLoader
    {
    public:
        AtomCurveLoader() = default;
        ~AtomCurveLoader() override = default;

        void SetEffectAsset(const AZ::Data::Asset<EffekseerEffectAsset>& effectAsset);
        void ClearEffectAsset();

        using Effekseer::CurveLoader::Load;

        Effekseer::CurveRef Load(const char16_t* path) override;

        void Unload(Effekseer::CurveRef data) override;

        void ClearCache();

    private:
        AZ::Data::Asset<EffekseerEffectAsset> m_effectAsset;
        AZStd::unordered_map<AZStd::string, Effekseer::CurveRef> m_cache;
    };
}
