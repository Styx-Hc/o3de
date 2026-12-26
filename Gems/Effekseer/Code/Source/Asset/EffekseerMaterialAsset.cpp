/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <Effekseer/EffekseerMaterialAsset.h>

#include <AzCore/Serialization/EditContext.h>
#include <AzCore/Serialization/SerializeContext.h>

namespace EffekseerGem
{
    void EffekseerMaterialAsset::Reflect(AZ::ReflectContext* context)
    {
        if (auto* serializeContext = azrtti_cast<AZ::SerializeContext*>(context))
        {
            if (serializeContext->FindClassData(azrtti_typeid<EffekseerMaterialAsset>()) != nullptr)
            {
                return;
            }

            serializeContext->Class<TextureSlot>()
                ->Version(1)
                ->Field("name", &TextureSlot::m_name)
                ->Field("index", &TextureSlot::m_index)
                ->Field("wrap", &TextureSlot::m_wrap);

            serializeContext->Class<UniformSlot>()
                ->Version(1)
                ->Field("name", &UniformSlot::m_name)
                ->Field("type", &UniformSlot::m_type)
                ->Field("defaults", &UniformSlot::m_defaults);

            serializeContext->Class<EffekseerMaterialAsset, AZ::Data::AssetData>()
                ->Version(1)
                ->Field("sourcePath", &EffekseerMaterialAsset::m_sourcePath)
                ->Field("shaderPath", &EffekseerMaterialAsset::m_shaderPath)
                ->Field("refractionShaderPath", &EffekseerMaterialAsset::m_refractionShaderPath)
                ->Field("shadingModel", &EffekseerMaterialAsset::m_shadingModel)
                ->Field("customData1Count", &EffekseerMaterialAsset::m_customData1Count)
                ->Field("customData2Count", &EffekseerMaterialAsset::m_customData2Count)
                ->Field("hasNormal", &EffekseerMaterialAsset::m_hasNormal)
                ->Field("hasRefraction", &EffekseerMaterialAsset::m_hasRefraction)
                ->Field("textures", &EffekseerMaterialAsset::m_textures)
                ->Field("uniforms", &EffekseerMaterialAsset::m_uniforms)
                ->Field("supported", &EffekseerMaterialAsset::m_supported)
                ->Field("unsupportedReason", &EffekseerMaterialAsset::m_unsupportedReason);

            if (AZ::EditContext* editContext = serializeContext->GetEditContext())
            {
                editContext->Class<EffekseerMaterialAsset>(
                    "Effekseer Material", "A cooked Effekseer material (.efkmat) and its Atom shader")
                    ->ClassElement(AZ::Edit::ClassElements::EditorData, "")
                    ->Attribute(AZ::Edit::Attributes::AutoExpand, true)
                    ->DataElement(AZ::Edit::UIHandlers::Default, &EffekseerMaterialAsset::m_sourcePath, "Source",
                        "Source-relative path of the .efkmat")
                    ->Attribute(AZ::Edit::Attributes::ReadOnly, true)
                    ->DataElement(AZ::Edit::UIHandlers::Default, &EffekseerMaterialAsset::m_shaderPath, "Shader",
                        "Product path of the generated Atom shader")
                    ->Attribute(AZ::Edit::Attributes::ReadOnly, true)
                    ->DataElement(AZ::Edit::UIHandlers::Default, &EffekseerMaterialAsset::m_refractionShaderPath,
                        "Refraction Shader", "Product path of the generated refraction-pass shader, when the material requests refraction")
                    ->Attribute(AZ::Edit::Attributes::ReadOnly, true)
                    ->DataElement(AZ::Edit::UIHandlers::Default, &EffekseerMaterialAsset::m_supported, "Supported",
                        "Whether the material can be rendered by this gem")
                    ->Attribute(AZ::Edit::Attributes::ReadOnly, true)
                    ->DataElement(AZ::Edit::UIHandlers::Default, &EffekseerMaterialAsset::m_unsupportedReason,
                        "Unsupported Reason", "Why the material is skipped, when it is")
                    ->Attribute(AZ::Edit::Attributes::ReadOnly, true);
            }
        }
    }
}
