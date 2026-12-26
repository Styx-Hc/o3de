/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <Runtime/EffekseerAtomSoundLoader.h>

#include <EffekseerInternal.h>

#include <Effekseer/EffekseerSoundAsset.h>

#include <AzCore/Asset/AssetManager.h>
#include <AzCore/Asset/AssetManagerBus.h>

namespace EffekseerGem
{
    void AtomSoundLoader::SetEffectAsset(const AZ::Data::Asset<EffekseerEffectAsset>& effectAsset)
    {
        if (m_effectAsset.GetId() != effectAsset.GetId())
        {
            m_cache.clear();
        }
        m_effectAsset = effectAsset;
    }

    void AtomSoundLoader::ClearEffectAsset()
    {
        m_effectAsset = {};
    }

    void AtomSoundLoader::ClearCache()
    {
        m_cache.clear();
    }

    Effekseer::SoundDataRef AtomSoundLoader::Load(const char16_t* path)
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
                "Effekseer requested sound '%s' before an effect asset was set on the sound loader.",
                reference.c_str());
            return nullptr;
        }

        const AZStd::string_view resolved = m_effectAsset->ResolveDependency(reference);
        if (resolved.empty())
        {
            AZ_Warning(LogWindow, false,
                "The effect '%s' references sound '%s', but the cooked asset has no resolved path for it. "
                "Rebuild the effect in the Asset Processor; the sound node stays silent.",
                m_effectAsset.GetHint().c_str(), reference.c_str());
            return nullptr;
        }

        const AZStd::string resolvedPath(resolved);
        AZ::Data::AssetId assetId;
        AZ::Data::AssetCatalogRequestBus::BroadcastResult(
            assetId,
            &AZ::Data::AssetCatalogRequests::GetAssetIdByPath,
            resolvedPath.c_str(),
            azrtti_typeid<EffekseerSoundAsset>(),
            false);
        if (!assetId.IsValid())
        {
            AZ_Warning(LogWindow, false,
                "Sound '%s' referenced by effect '%s' resolved to '%s', which is not in the asset catalog. "
                "Make sure the .wav is inside the project or gem asset folders and has been processed.",
                reference.c_str(), m_effectAsset.GetHint().c_str(), resolvedPath.c_str());
            return nullptr;
        }

        AZ::Data::Asset<EffekseerSoundAsset> soundAsset =
            AZ::Data::AssetManager::Instance().GetAsset<EffekseerSoundAsset>(
                assetId, AZ::Data::AssetLoadBehavior::PreLoad);
        if (!soundAsset)
        {
            return nullptr;
        }

        soundAsset.BlockUntilLoadComplete();
        if (!soundAsset.IsReady() || soundAsset->m_waveData.empty())
        {
            AZ_Warning(LogWindow, false, "Sound '%s' (%s) failed to load; its node stays silent.",
                reference.c_str(), resolvedPath.c_str());
            return nullptr;
        }

        DecodedWave decoded;
        AZStd::string decodeError;
        if (!DecodeWav(soundAsset->m_waveData.data(), soundAsset->m_waveData.size(), decoded, decodeError))
        {
            AZ_Warning(LogWindow, false, "Sound '%s' (%s) could not be decoded: %s", reference.c_str(),
                resolvedPath.c_str(), decodeError.c_str());
            return nullptr;
        }

        Effekseer::SoundDataRef soundData = Effekseer::MakeRefPtr<AtomSoundData>();
        static_cast<AtomSoundData*>(soundData.Get())->m_wave = AZStd::move(decoded);
        m_cache.emplace(reference, soundData);
        return soundData;
    }

    void AtomSoundLoader::Unload(Effekseer::SoundDataRef data)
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
