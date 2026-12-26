/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <Runtime/EffekseerAtomTextureLoader.h>

#include <EffekseerInternal.h>
#include <Rendering/EffekseerAtomRenderer.h>

#include <Atom/RPI.Public/Image/StreamingImage.h>
#include <Atom/RPI.Public/RPIUtils.h>
#include <Atom/RPI.Reflect/Asset/AssetUtils.h>
#include <Atom/RPI.Reflect/Image/StreamingImageAsset.h>

#include <AzCore/Asset/AssetManager.h>
#include <AzCore/Debug/Trace.h>

namespace EffekseerGem
{
    void AtomTextureLoader::SetEffectAsset(const AZ::Data::Asset<EffekseerEffectAsset>& effectAsset)
    {
        if (m_effectAsset.GetId() != effectAsset.GetId())
        {
            m_cache.clear();
        }
        m_effectAsset = effectAsset;
    }

    void AtomTextureLoader::ClearEffectAsset()
    {
        m_effectAsset = {};
        m_cache.clear();
    }

    Effekseer::TextureRef AtomTextureLoader::Load(const char16_t* path, Effekseer::TextureType)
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
                "Effekseer requested texture '%s' before an effect asset was set on the texture loader.",
                reference.c_str());
            return nullptr;
        }

        const AZStd::string_view resolved = m_effectAsset->ResolveDependency(reference);
        if (resolved.empty())
        {
            AZ_Warning(LogWindow, false,
                "The effect '%s' references texture '%s', but the cooked asset has no resolved path for it. "
                "Rebuild the effect in the Asset Processor; the effect is drawn with a white placeholder.",
                m_effectAsset.GetHint().c_str(), reference.c_str());
            return nullptr;
        }

        AZStd::string productPath(resolved);
        productPath += ".streamingimage";

        const AZ::Data::AssetId assetId = AZ::RPI::AssetUtils::GetAssetIdForProductPath(productPath.c_str());
        if (!assetId.IsValid())
        {
            AZ_Warning(LogWindow, false,
                "Texture '%s' referenced by effect '%s' resolved to '%s', which is not in the asset catalog. "
                "Make sure the texture is inside the project or gem asset folders and has been processed.",
                reference.c_str(), m_effectAsset.GetHint().c_str(), productPath.c_str());
            return nullptr;
        }

        AZ::Data::Asset<AZ::RPI::StreamingImageAsset> imageAsset =
            AZ::Data::AssetManager::Instance().GetAsset<AZ::RPI::StreamingImageAsset>(
                assetId, AZ::Data::AssetLoadBehavior::PreLoad);
        if (!imageAsset)
        {
            return nullptr;
        }

        imageAsset.BlockUntilLoadComplete();
        if (!imageAsset.IsReady())
        {
            AZ_Warning(LogWindow, false,
                "Texture '%s' (%s) failed to load; the effect is drawn with a white placeholder.",
                reference.c_str(), productPath.c_str());
            return nullptr;
        }

        AZ::Data::Instance<AZ::RPI::Image> image = AZ::RPI::StreamingImage::FindOrCreate(imageAsset);
        if (image.get() == nullptr || image->GetImageView() == nullptr)
        {
            AZ_Warning(LogWindow, false, "Texture '%s' produced no image view.", productPath.c_str());
            return nullptr;
        }

        Effekseer::TextureRef texture = Effekseer::TextureRef(new Effekseer::Texture());
        texture->SetBackend(Effekseer::Backend::TextureRef(aznew Rendering::AtomTexture(image, image->GetImageView())));

        m_cache.emplace(reference, texture);
        return texture;
    }

    void AtomTextureLoader::Unload(Effekseer::TextureRef)
    {
    }
}
