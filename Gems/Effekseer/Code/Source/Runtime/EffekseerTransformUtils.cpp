/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <Runtime/EffekseerTransformUtils.h>

#include <AzCore/Math/MathUtils.h>
#include <AzCore/Math/Vector4.h>

namespace EffekseerGem
{
    Effekseer::CoordinateSystemTransform CreateO3DECoordinateSystemTransform()
    {
        Effekseer::CoordinateSystemTransform transform;
        transform.ToExternal.RotationX(AZ::Constants::HalfPi);
        return transform;
    }

    Effekseer::Matrix43 ToEffekseerMatrix(const AZ::Transform& transform)
    {
        const AZ::Vector3 basisX = transform.GetBasisX();
        const AZ::Vector3 basisY = transform.GetBasisY();
        const AZ::Vector3 basisZ = transform.GetBasisZ();
        const AZ::Vector3 translation = transform.GetTranslation();

        Effekseer::Matrix43 result;
        result.Indentity();

        result.Value[0][0] = basisX.GetX();
        result.Value[0][1] = basisX.GetY();
        result.Value[0][2] = basisX.GetZ();

        result.Value[1][0] = basisY.GetX();
        result.Value[1][1] = basisY.GetY();
        result.Value[1][2] = basisY.GetZ();

        result.Value[2][0] = basisZ.GetX();
        result.Value[2][1] = basisZ.GetY();
        result.Value[2][2] = basisZ.GetZ();

        result.Value[3][0] = translation.GetX();
        result.Value[3][1] = translation.GetY();
        result.Value[3][2] = translation.GetZ();

        return result;
    }

    Effekseer::Matrix44 ToEffekseerMatrix(const AZ::Matrix4x4& matrix)
    {
        Effekseer::Matrix44 result;
        for (int row = 0; row < 4; ++row)
        {
            const AZ::Vector4 sourceRow = matrix.GetRow(row);
            for (int column = 0; column < 4; ++column)
            {
                result.Values[column][row] = sourceRow.GetElement(column);
            }
        }
        return result;
    }

    Effekseer::Color ToEffekseerColor(const AZ::Color& color)
    {
        const float red = AZ::GetClamp(color.GetR(), 0.0f, 1.0f);
        const float green = AZ::GetClamp(color.GetG(), 0.0f, 1.0f);
        const float blue = AZ::GetClamp(color.GetB(), 0.0f, 1.0f);
        const float alpha = AZ::GetClamp(color.GetA(), 0.0f, 1.0f);

        return Effekseer::Color(
            static_cast<uint8_t>(red * 255.0f + 0.5f),
            static_cast<uint8_t>(green * 255.0f + 0.5f),
            static_cast<uint8_t>(blue * 255.0f + 0.5f),
            static_cast<uint8_t>(alpha * 255.0f + 0.5f));
    }

    bool IsReverseDepthProjection(const AZ::Matrix4x4& viewToClip)
    {
        const auto projectDepth = [&viewToClip](float viewZ)
        {
            const AZ::Vector4 clip = viewToClip * AZ::Vector4(0.0f, 0.0f, viewZ, 1.0f);
            const float w = clip.GetW();
            if (AZ::IsCloseMag(w, 0.0f, 1e-6f))
            {
                return 0.0f;
            }
            return clip.GetZ() / w;
        };

        const float nearDepth = projectDepth(-1.0f);
        const float farDepth = projectDepth(-10.0f);
        return nearDepth > farDepth;
    }

    bool ExtractNearFar(const AZ::Matrix4x4& viewToClip, float& nearDistance, float& farDistance)
    {
        const float m22 = viewToClip.GetElement(2, 2);
        const float m23 = viewToClip.GetElement(2, 3);
        const float m32 = viewToClip.GetElement(3, 2);

        if (!AZ::IsClose(m32, -1.0f, 1e-3f))
        {
            return false;
        }

        if (AZ::IsCloseMag(m23, 0.0f, 1e-8f))
        {
            return false;
        }

        constexpr float InfiniteFarDistance = 100000.0f;

        if (IsReverseDepthProjection(viewToClip))
        {
            nearDistance = m23 / (1.0f + m22);
            farDistance = AZ::IsCloseMag(m22, 0.0f, 1e-6f) ? InfiniteFarDistance : m23 / m22;
        }
        else
        {
            nearDistance = m23 / m22;
            farDistance = AZ::IsCloseMag(m22, 0.0f, 1e-6f) ? InfiniteFarDistance : m23 / (1.0f + m22);
        }

        return nearDistance > 0.0f && farDistance > nearDistance;
    }
}
