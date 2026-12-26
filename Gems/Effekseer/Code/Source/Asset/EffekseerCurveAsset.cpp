/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <Effekseer/EffekseerCurveAsset.h>

#include <AzCore/Serialization/SerializeContext.h>

namespace EffekseerGem
{
    void EffekseerCurveAsset::Reflect(AZ::ReflectContext* context)
    {
        if (AZ::SerializeContext* serializeContext = azrtti_cast<AZ::SerializeContext*>(context))
        {
            if (serializeContext->FindClassData(azrtti_typeid<EffekseerCurveAsset>()) != nullptr)
            {
                return;
            }

            serializeContext->Class<EffekseerCurveAsset, AZ::Data::AssetData>()
                ->Version(1)
                ->Field("curveData", &EffekseerCurveAsset::m_curveData)
                ->Field("sourcePath", &EffekseerCurveAsset::m_sourcePath)
                ->Field("controlPointCount", &EffekseerCurveAsset::m_controlPointCount)
                ->Field("order", &EffekseerCurveAsset::m_order)
                ->Field("dimension", &EffekseerCurveAsset::m_dimension)
                ->Field("length", &EffekseerCurveAsset::m_length);
        }
    }
}
