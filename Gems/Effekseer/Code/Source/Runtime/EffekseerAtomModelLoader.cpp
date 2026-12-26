/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <Runtime/EffekseerAtomModelLoader.h>

#include <Effekseer/EffekseerModelAsset.h>
#include <EffekseerInternal.h>

#include <AzCore/Asset/AssetManager.h>
#include <AzCore/Asset/AssetManagerBus.h>
#include <AzCore/Debug/Trace.h>

namespace EffekseerGem
{
    AtomModelLoader::AtomModelLoader(Effekseer::Backend::GraphicsDeviceRef graphicsDevice)
        : m_graphicsDevice(AZStd::move(graphicsDevice))
    {
    }

    void AtomModelLoader::SetEffectAsset(const AZ::Data::Asset<EffekseerEffectAsset>& effectAsset)
    {
        if (m_effectAsset.GetId() != effectAsset.GetId())
        {
            m_cache.clear();
        }
        m_effectAsset = effectAsset;
    }

    void AtomModelLoader::ClearEffectAsset()
    {
        m_effectAsset = {};
    }

    void AtomModelLoader::ClearCache()
    {
        m_cache.clear();
    }

    Effekseer::ModelRef AtomModelLoader::CreateModel(const void* data, int32_t size, const char* description)
    {
        if (data == nullptr || size <= 0)
        {
            AZ_Warning(LogWindow, false, "Effekseer model '%s' has no data.", description);
            return nullptr;
        }

        Effekseer::ModelRef model = Effekseer::MakeRefPtr<Effekseer::Model>(data, size);
        if (model == nullptr || !model->GetIsValid())
        {
            AZ_Error(LogWindow, false,
                "Effekseer rejected model '%s' (%d bytes). The cooked asset is corrupt; delete it from the "
                "asset cache so it is rebuilt from the .efkmodel source.",
                description, size);
            return nullptr;
        }

        if (!model->StoreBufferToGPU(m_graphicsDevice.Get(), false))
        {
            AZ_Error(LogWindow, false,
                "Effekseer could not allocate GPU buffers for model '%s' (%d frame(s)). The model will not "
                "be drawn, but model-based spawning can still sample it.",
                description, model->GetFrameCount());
        }

        if (!model->GenerateWireIndexBuffer(m_graphicsDevice.Get()))
        {
            AZ_Warning(LogWindow, false,
                "Effekseer could not build the wireframe index buffer for model '%s'; the wireframe view "
                "will draw nothing for it.", description);
        }

        return model;
    }

    Effekseer::ModelRef AtomModelLoader::Load(const char16_t* path)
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
                "Effekseer requested model '%s' before an effect asset was set on the model loader.",
                reference.c_str());
            return nullptr;
        }

        const AZStd::string_view resolved = m_effectAsset->ResolveDependency(reference);
        if (resolved.empty())
        {
            AZ_Warning(LogWindow, false,
                "The effect '%s' references model '%s', but the cooked asset has no resolved path for it. "
                "Rebuild the effect in the Asset Processor. Model particles using it will not be drawn.",
                m_effectAsset.GetHint().c_str(), reference.c_str());
            return nullptr;
        }

        const AZStd::string resolvedPath(resolved);
        AZ::Data::AssetId assetId;
        AZ::Data::AssetCatalogRequestBus::BroadcastResult(
            assetId,
            &AZ::Data::AssetCatalogRequests::GetAssetIdByPath,
            resolvedPath.c_str(),
            azrtti_typeid<EffekseerModelAsset>(),
            false);
        if (!assetId.IsValid())
        {
            AZ_Warning(LogWindow, false,
                "Model '%s' referenced by effect '%s' resolved to '%s', which is not in the asset catalog. "
                "Make sure the .efkmodel is inside the project or gem asset folders and has been processed.",
                reference.c_str(), m_effectAsset.GetHint().c_str(), resolvedPath.c_str());
            return nullptr;
        }

        AZ::Data::Asset<EffekseerModelAsset> modelAsset =
            AZ::Data::AssetManager::Instance().GetAsset<EffekseerModelAsset>(
                assetId, AZ::Data::AssetLoadBehavior::PreLoad);
        if (!modelAsset)
        {
            return nullptr;
        }

        modelAsset.BlockUntilLoadComplete();
        if (!modelAsset.IsReady() || modelAsset->m_modelData.empty())
        {
            AZ_Warning(LogWindow, false,
                "Model '%s' (%s) failed to load. Model particles using it will not be drawn.",
                reference.c_str(), resolved.data());
            return nullptr;
        }

        Effekseer::ModelRef model = CreateModel(
            modelAsset->m_modelData.data(),
            static_cast<int32_t>(modelAsset->m_modelData.size()),
            resolvedPath.c_str());
        if (model == nullptr)
        {
            return nullptr;
        }

        m_cache.emplace(reference, model);
        return model;
    }

    Effekseer::ModelRef AtomModelLoader::Load(const void* data, int32_t size)
    {
        return CreateModel(data, size, "(in memory)");
    }

    void AtomModelLoader::Unload(Effekseer::ModelRef data)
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
