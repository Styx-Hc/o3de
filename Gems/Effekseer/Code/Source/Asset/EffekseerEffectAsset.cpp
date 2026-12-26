/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <Effekseer/EffekseerEffectAsset.h>

#include <AzCore/Asset/AssetSerializer.h>
#include <AzCore/Serialization/EditContext.h>
#include <AzCore/Serialization/SerializeContext.h>
#include <AzCore/std/string/string.h>
#include <AzCore/StringFunc/StringFunc.h>
#include <cctype>

namespace EffekseerGem
{
    namespace
    {
        char ToLowerAscii(char value)
        {
            return (value >= 'A' && value <= 'Z') ? static_cast<char>(value - 'A' + 'a') : value;
        }

        bool PathsMatch(AZStd::string_view lhs, AZStd::string_view rhs)
        {
            if (lhs.size() != rhs.size())
            {
                return false;
            }

            for (size_t i = 0; i < lhs.size(); ++i)
            {
                char a = lhs[i];
                char b = rhs[i];
                if (a == '\\')
                {
                    a = '/';
                }
                if (b == '\\')
                {
                    b = '/';
                }
                if (ToLowerAscii(a) != ToLowerAscii(b))
                {
                    return false;
                }
            }

            return true;
        }
    }

    void EffekseerEffectAsset::Reflect(AZ::ReflectContext* context)
    {
        if (auto* serializeContext = azrtti_cast<AZ::SerializeContext*>(context))
        {
            if (serializeContext->FindClassData(azrtti_typeid<EffekseerEffectAsset>()) != nullptr)
            {
                return;
            }

            serializeContext->Class<EffekseerEffectAsset, AZ::Data::AssetData>()
                ->Version(1)
                ->Field("effectData", &EffekseerEffectAsset::m_effectData)
                ->Field("sourcePath", &EffekseerEffectAsset::m_sourcePath)
                ->Field("dependencies", &EffekseerEffectAsset::m_dependencies)
                ->Field("designerLoopStartFrame", &EffekseerEffectAsset::m_designerLoopStartFrame)
                ->Field("designerLoopEndFrame", &EffekseerEffectAsset::m_designerLoopEndFrame)
                ->Field("designerLoop", &EffekseerEffectAsset::m_designerLoop);

            serializeContext->Class<EffekseerEffectAsset::Dependency>()
                ->Version(1)
                ->Field("reference", &EffekseerEffectAsset::Dependency::m_reference)
                ->Field("sourcePath", &EffekseerEffectAsset::Dependency::m_sourcePath)
                ->Field("kind", &EffekseerEffectAsset::Dependency::m_kind);

            serializeContext->RegisterGenericType<AZ::Data::Asset<EffekseerEffectAsset>>();

            if (AZ::EditContext* editContext = serializeContext->GetEditContext())
            {
                editContext->Class<EffekseerEffectAsset>("Effekseer Effect", "A compiled Effekseer effect (.efkefc)")
                    ->ClassElement(AZ::Edit::ClassElements::EditorData, "")
                    ->Attribute(AZ::Edit::Attributes::AutoExpand, true)
                    ->DataElement(
                        AZ::Edit::UIHandlers::Default, &EffekseerEffectAsset::m_sourcePath, "Source", "Source-relative path of the .efkefc")
                    ->Attribute(AZ::Edit::Attributes::ReadOnly, true)
                    ->DataElement(
                        AZ::Edit::UIHandlers::Default, &EffekseerEffectAsset::m_dependencies, "Dependencies", "Resources the effect references")
                    ->Attribute(AZ::Edit::Attributes::ReadOnly, true)
                    ->DataElement(
                        AZ::Edit::UIHandlers::Default, &EffekseerEffectAsset::m_designerLoop, "Designer Loop",
                        "The .efkproj sibling asked the designer to loop a playback range")
                    ->Attribute(AZ::Edit::Attributes::ReadOnly, true)
                    ->DataElement(
                        AZ::Edit::UIHandlers::Default, &EffekseerEffectAsset::m_designerLoopStartFrame, "Loop Start Frame",
                        "First frame of the designer's loop range")
                    ->Attribute(AZ::Edit::Attributes::ReadOnly, true)
                    ->DataElement(
                        AZ::Edit::UIHandlers::Default, &EffekseerEffectAsset::m_designerLoopEndFrame, "Loop End Frame",
                        "One past the last frame of the designer's loop range")
                    ->Attribute(AZ::Edit::Attributes::ReadOnly, true);

                editContext->Class<EffekseerEffectAsset::Dependency>("Effekseer Effect Dependency", "")
                    ->DataElement(AZ::Edit::UIHandlers::Default, &EffekseerEffectAsset::Dependency::m_reference, "Reference", "")
                    ->Attribute(AZ::Edit::Attributes::ReadOnly, true)
                    ->DataElement(AZ::Edit::UIHandlers::Default, &EffekseerEffectAsset::Dependency::m_sourcePath, "Resolved Path", "")
                    ->Attribute(AZ::Edit::Attributes::ReadOnly, true)
                    ->DataElement(AZ::Edit::UIHandlers::Default, &EffekseerEffectAsset::Dependency::m_kind, "Kind", "")
                    ->Attribute(AZ::Edit::Attributes::ReadOnly, true);
            }
        }
    }

    AZStd::string_view EffekseerEffectAsset::ResolveDependency(AZStd::string_view reference) const
    {
        for (const Dependency& dependency : m_dependencies)
        {
            if (PathsMatch(dependency.m_reference, reference))
            {
                return dependency.m_sourcePath;
            }
        }

        return {};
    }

    AZStd::vector<const EffekseerEffectAsset::Dependency*> EffekseerEffectAsset::GetDependenciesOfKind(AZStd::string_view kind) const
    {
        AZStd::vector<const Dependency*> result;

        const bool wantsImages = kind == "texture";
        for (const Dependency& dependency : m_dependencies)
        {
            const bool isImage = dependency.m_kind == "texture" || dependency.m_kind == "normal" || dependency.m_kind == "distortion";
            if ((wantsImages && isImage) || (!wantsImages && dependency.m_kind == kind))
            {
                result.push_back(&dependency);
            }
        }

        return result;
    }
}
