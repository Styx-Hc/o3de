/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <Runtime/EffekseerAtomCurveLoader.h>

#include <EffekseerInternal.h>

#include <Effekseer/EffekseerCurveAsset.h>

#include <AzCore/Asset/AssetManager.h>
#include <AzCore/Asset/AssetManagerBus.h>

namespace EffekseerGem
{
    void AtomCurveLoader::SetEffectAsset(const AZ::Data::Asset<EffekseerEffectAsset>& effectAsset)
    {
        if (m_effectAsset.GetId() != effectAsset.GetId())
        {
            m_cache.clear();
        }
        m_effectAsset = effectAsset;
    }

    void AtomCurveLoader::ClearEffectAsset()
    {
        m_effectAsset = {};
    }

    void AtomCurveLoader::ClearCache()
    {
        m_cache.clear();
    }

    Effekseer::CurveRef AtomCurveLoader::Load(const char16_t* path)
    {
        const AZStd::string reference = FromUtf16(path);
        if (reference.empty())
        {
            return nullptr;
        }

        if (auto cached = m_cache.find(reference); cached != m_cache.end())
        {
            return cached->second;
        }

        if (!m_effectAsset.IsReady())
        {
            AZ_WarningOnce(LogWindow, false,
                "Effekseer requested curve '%s' before an effect asset was set on the curve loader.",
                reference.c_str());
            return nullptr;
        }

        const AZStd::string_view resolved = m_effectAsset->ResolveDependency(reference);
        if (resolved.empty())
        {
            AZ_Warning(LogWindow, false,
                "The effect '%s' references curve '%s', but the cooked asset has no resolved path for it. "
                "Rebuild the effect in the Asset Processor; curve-driven particles collapse to the emitter.",
                m_effectAsset.GetHint().c_str(), reference.c_str());
            return nullptr;
        }

        const AZStd::string resolvedPath(resolved);
        AZ::Data::AssetId assetId;
        AZ::Data::AssetCatalogRequestBus::BroadcastResult(
            assetId,
            &AZ::Data::AssetCatalogRequests::GetAssetIdByPath,
            resolvedPath.c_str(),
            azrtti_typeid<EffekseerCurveAsset>(),
            false);
        if (!assetId.IsValid())
        {
            AZ_Warning(LogWindow, false,
                "Curve '%s' referenced by effect '%s' resolved to '%s', which is not in the asset catalog. "
                "Make sure the .efkcurve is inside the project or gem asset folders and has been processed.",
                reference.c_str(), m_effectAsset.GetHint().c_str(), resolvedPath.c_str());
            return nullptr;
        }

        AZ::Data::Asset<EffekseerCurveAsset> curveAsset =
            AZ::Data::AssetManager::Instance().GetAsset<EffekseerCurveAsset>(
                assetId, AZ::Data::AssetLoadBehavior::PreLoad);
        if (!curveAsset)
        {
            return nullptr;
        }

        curveAsset.BlockUntilLoadComplete();
        if (!curveAsset.IsReady() || curveAsset->m_curveData.empty())
        {
            AZ_Warning(LogWindow, false,
                "Curve '%s' (%s) failed to load. Curve-driven particles will collapse to the emitter.",
                reference.c_str(), resolvedPath.c_str());
            return nullptr;
        }

        Effekseer::CurveRef curve = Effekseer::CurveLoader::Load(
            curveAsset->m_curveData.data(), static_cast<int32_t>(curveAsset->m_curveData.size()));
        if (curve == nullptr)
        {
            AZ_Error(LogWindow, false,
                "Effekseer rejected the cooked curve '%s' (%zu bytes). The product is corrupt; delete it "
                "from the asset cache so it is rebuilt from the .efkcurve source.",
                resolvedPath.c_str(), curveAsset->m_curveData.size());
            return nullptr;
        }

        m_cache.emplace(reference, curve);
        return curve;
    }

    void AtomCurveLoader::Unload(Effekseer::CurveRef data)
    {
        if (data == nullptr)
        {
            return;
        }

        for (auto it = m_cache.begin(); it != m_cache.end();)
        {
            it = it->second.Get() == data.Get() ? m_cache.erase(it) : ++it;
        }
    }
}
