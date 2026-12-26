/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#pragma once

#include <AzCore/Math/Color.h>
#include <AzCore/Math/Matrix4x4.h>
#include <AzCore/Math/Transform.h>

#include <Effekseer.h>

namespace EffekseerGem
{
    Effekseer::CoordinateSystemTransform CreateO3DECoordinateSystemTransform();

    Effekseer::Matrix43 ToEffekseerMatrix(const AZ::Transform& transform);

    Effekseer::Matrix44 ToEffekseerMatrix(const AZ::Matrix4x4& matrix);

    Effekseer::Color ToEffekseerColor(const AZ::Color& color);

    bool IsReverseDepthProjection(const AZ::Matrix4x4& viewToClip);

    bool ExtractNearFar(const AZ::Matrix4x4& viewToClip, float& nearDistance, float& farDistance);
}
