/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <Runtime/EffekseerAtomMaterialLoader.h>

#include <EffekseerInternal.h>
#include <Rendering/EffekseerAtomRenderer.h>

#include <Effekseer/EffekseerMaterialAsset.h>

#include <Atom/RPI.Public/Shader/Shader.h>
#include <Atom/RPI.Reflect/Asset/AssetUtils.h>
#include <Atom/RPI.Reflect/Shader/ShaderAsset.h>

#include <AzCore/Asset/AssetManager.h>
#include <AzCore/Asset/AssetManagerBus.h>
#include <AzCore/std/algorithm.h>

namespace EffekseerGem
{
    AtomMaterialLoader::~AtomMaterialLoader()
    {
        ClearCache();
    }

    void AtomMaterialLoader::SetEffectAsset(const AZ::Data::Asset<EffekseerEffectAsset>& effectAsset)
    {
        if (m_effectAsset.GetId() != effectAsset.GetId())
        {
            m_cache.clear();
        }
        m_effectAsset = effectAsset;
    }

    void AtomMaterialLoader::ClearEffectAsset()
    {
        m_effectAsset = {};
    }

    void AtomMaterialLoader::ClearCache()
    {
        for (auto& entry : m_shaders)
        {
            for (Rendering::AtomShader* shader : entry.second)
            {
                delete shader;
            }
        }
        m_shaders.clear();
        m_cache.clear();
    }

    Effekseer::MaterialRef AtomMaterialLoader::Load(const char16_t* path)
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
                "Effekseer requested material '%s' before an effect asset was set on the material loader.",
                reference.c_str());
            return nullptr;
        }

        const AZStd::string_view resolved = m_effectAsset->ResolveDependency(reference);
        if (resolved.empty())
        {
            AZ_Warning(LogWindow, false,
                "The effect '%s' references material '%s', but the cooked asset has no resolved path for it. "
                "Rebuild the effect in the Asset Processor; nodes using the material stay invisible.",
                m_effectAsset.GetHint().c_str(), reference.c_str());
            return nullptr;
        }

        const AZStd::string resolvedPath(resolved);
        AZ::Data::AssetId assetId;
        AZ::Data::AssetCatalogRequestBus::BroadcastResult(
            assetId,
            &AZ::Data::AssetCatalogRequests::GetAssetIdByPath,
            resolvedPath.c_str(),
            azrtti_typeid<EffekseerMaterialAsset>(),
            false);
        if (!assetId.IsValid())
        {
            AZ_Warning(LogWindow, false,
                "Material '%s' referenced by effect '%s' resolved to '%s', which is not in the asset catalog. "
                "Make sure the .efkmat is inside the project or gem asset folders and has been processed.",
                reference.c_str(), m_effectAsset.GetHint().c_str(), resolvedPath.c_str());
            return nullptr;
        }

        AZ::Data::Asset<EffekseerMaterialAsset> materialAsset =
            AZ::Data::AssetManager::Instance().GetAsset<EffekseerMaterialAsset>(
                assetId, AZ::Data::AssetLoadBehavior::PreLoad);
        if (!materialAsset)
        {
            return nullptr;
        }

        materialAsset.BlockUntilLoadComplete();
        if (!materialAsset.IsReady())
        {
            AZ_Warning(LogWindow, false, "Material '%s' (%s) failed to load.", reference.c_str(), resolvedPath.c_str());
            return nullptr;
        }

        if (!materialAsset->m_supported)
        {
            AZ_WarningOnce(LogWindow, false,
                "Effekseer material '%s' is not supported and will not be drawn: %s.",
                resolvedPath.c_str(), materialAsset->m_unsupportedReason.c_str());
            return nullptr;
        }

        Effekseer::MaterialRef material = Effekseer::MakeRefPtr<Effekseer::Material>();
        material->ShadingModel =
            materialAsset->m_shadingModel == 0 ? Effekseer::ShadingModelType::Lit : Effekseer::ShadingModelType::Unlit;
        material->IsSimpleVertex = false;
        material->CustomData1 = static_cast<int32_t>(materialAsset->m_customData1Count);
        material->CustomData2 = static_cast<int32_t>(materialAsset->m_customData2Count);
        material->TextureCount = static_cast<int32_t>(materialAsset->m_textures.size());
        material->UniformCount = static_cast<int32_t>(materialAsset->m_uniforms.size());

        for (size_t index = 0; index < materialAsset->m_textures.size() && index < material->TextureWrapTypes.size(); ++index)
        {
            material->TextureWrapTypes[index] =
                static_cast<Effekseer::TextureWrapType>(materialAsset->m_textures[index].m_wrap);
        }

        AZ::Data::Instance<AZ::RPI::Shader> materialShader;
        const AZStd::string& shaderPath = materialAsset->m_shaderPath;
        if (!shaderPath.empty())
        {
            const AZ::Data::Asset<AZ::RPI::ShaderAsset> shaderAsset = AZ::RPI::AssetUtils::LoadAssetByProductPath<AZ::RPI::ShaderAsset>(
                shaderPath.c_str(), AZ::RPI::AssetUtils::TraceLevel::Warning);
            if (shaderAsset.GetId().IsValid())
            {
                materialShader = AZ::RPI::Shader::FindOrCreate(shaderAsset);
            }
        }

        const bool lit = material->ShadingModel == Effekseer::ShadingModelType::Lit;
        Rendering::AtomShader* shader = nullptr;
        if (materialShader.get() != nullptr)
        {
            shader = aznew Rendering::AtomMaterialShader(materialShader, materialAsset, lit);
        }
        else
        {
            AZ_WarningOnce(LogWindow, false,
                "Effekseer material '%s': the generated shader '%s' could not be loaded. Material nodes using "
                "it draw with their base colour only.",
                reference.c_str(), shaderPath.c_str());
            shader = aznew Rendering::AtomShader(
                lit ? EffekseerRenderer::RendererShaderType::AdvancedLit
                    : EffekseerRenderer::RendererShaderType::AdvancedUnlit);
        }
        material->UserPtr = shader;
        material->ModelUserPtr = shader;

        if (materialAsset->m_hasRefraction && !materialAsset->m_refractionShaderPath.empty())
        {
            const AZ::Data::Asset<AZ::RPI::ShaderAsset> refractionShaderAsset =
                AZ::RPI::AssetUtils::LoadAssetByProductPath<AZ::RPI::ShaderAsset>(
                    materialAsset->m_refractionShaderPath.c_str(), AZ::RPI::AssetUtils::TraceLevel::Warning);
            if (refractionShaderAsset.GetId().IsValid())
            {
                AZ::Data::Instance<AZ::RPI::Shader> refractionShader = AZ::RPI::Shader::FindOrCreate(refractionShaderAsset);
                if (refractionShader.get() != nullptr)
                {
                    Rendering::AtomMaterialShader* refractionHandle =
                        aznew Rendering::AtomMaterialShader(refractionShader, materialAsset, lit, true);
                    material->RefractionUserPtr = refractionHandle;
                    material->IsRefractionRequired = true;
                }
            }
            if (material->RefractionUserPtr == nullptr)
            {
                AZ_WarningOnce(LogWindow, false,
                    "Effekseer material '%s': the refraction shader '%s' could not be loaded. Nodes using it "
                    "draw their colour without the background distortion.",
                    reference.c_str(), materialAsset->m_refractionShaderPath.c_str());
            }
        }

        m_shaders[material.Get()].push_back(shader);
        if (Rendering::AtomShader* refractionHandle = static_cast<Rendering::AtomShader*>(material->RefractionUserPtr))
        {
            m_shaders[material.Get()].push_back(refractionHandle);
        }
        m_cache.emplace(reference, material);

        return material;
    }

    void AtomMaterialLoader::Unload(Effekseer::MaterialRef data)
    {
        if (data == nullptr)
        {
            return;
        }

        for (auto it = m_cache.begin(); it != m_cache.end();)
        {
            if (it->second.Get() != data.Get())
            {
                ++it;
                continue;
            }

            if (auto shader = m_shaders.find(data.Get()); shader != m_shaders.end())
            {
                for (Rendering::AtomShader* handle : shader->second)
                {
                    delete handle;
                }
                m_shaders.erase(shader);
            }
            it = m_cache.erase(it);
        }
    }
}
