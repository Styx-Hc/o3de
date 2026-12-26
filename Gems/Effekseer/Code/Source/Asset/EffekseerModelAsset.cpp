/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <Effekseer/EffekseerModelAsset.h>

#include <AzCore/Serialization/EditContext.h>
#include <AzCore/Serialization/SerializeContext.h>

namespace EffekseerGem
{
    void EffekseerModelAsset::Reflect(AZ::ReflectContext* context)
    {
        if (auto* serializeContext = azrtti_cast<AZ::SerializeContext*>(context))
        {
            if (serializeContext->FindClassData(azrtti_typeid<EffekseerModelAsset>()) != nullptr)
            {
                return;
            }

            serializeContext->Class<EffekseerModelAsset, AZ::Data::AssetData>()
                ->Version(1)
                ->Field("modelData", &EffekseerModelAsset::m_modelData)
                ->Field("sourcePath", &EffekseerModelAsset::m_sourcePath)
                ->Field("vertexCount", &EffekseerModelAsset::m_vertexCount)
                ->Field("faceCount", &EffekseerModelAsset::m_faceCount)
                ->Field("frameCount", &EffekseerModelAsset::m_frameCount)
                ->Field("formatVersion", &EffekseerModelAsset::m_formatVersion);

            if (AZ::EditContext* editContext = serializeContext->GetEditContext())
            {
                editContext->Class<EffekseerModelAsset>(
                    "Effekseer Model", "A compiled Effekseer model (.efkmodel) used by model particles")
                    ->ClassElement(AZ::Edit::ClassElements::EditorData, "")
                    ->Attribute(AZ::Edit::Attributes::AutoExpand, true)
                    ->DataElement(AZ::Edit::UIHandlers::Default, &EffekseerModelAsset::m_sourcePath, "Source",
                        "Source-relative path of the .efkmodel")
                    ->Attribute(AZ::Edit::Attributes::ReadOnly, true)
                    ->DataElement(AZ::Edit::UIHandlers::Default, &EffekseerModelAsset::m_vertexCount, "Vertices",
                        "Vertex count of the first animation frame")
                    ->Attribute(AZ::Edit::Attributes::ReadOnly, true)
                    ->DataElement(AZ::Edit::UIHandlers::Default, &EffekseerModelAsset::m_faceCount, "Triangles",
                        "Triangle count of the first animation frame")
                    ->Attribute(AZ::Edit::Attributes::ReadOnly, true)
                    ->DataElement(AZ::Edit::UIHandlers::Default, &EffekseerModelAsset::m_frameCount, "Frames",
                        "Number of model animation frames")
                    ->Attribute(AZ::Edit::Attributes::ReadOnly, true)
                    ->DataElement(AZ::Edit::UIHandlers::Default, &EffekseerModelAsset::m_formatVersion, "Format Version",
                        "Version field stored in the .efkmodel file")
                    ->Attribute(AZ::Edit::Attributes::ReadOnly, true);
            }
        }
    }
}
