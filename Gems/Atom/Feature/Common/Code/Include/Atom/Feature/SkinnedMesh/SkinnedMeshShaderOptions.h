/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#pragma once

#include <stdint.h>

namespace AZ
{
    namespace Render
    {
        enum class SkinningMethod : uint8_t
        {
            DualQuaternion = 0,
            LinearSkinning,
            NoSkinning
        };

        struct SkinnedMeshShaderOptions
        {
            SkinningMethod m_skinningMethod = SkinningMethod::LinearSkinning;
            bool m_applyMorphTargets = false;
            // When true, the shader swaps each 16-bit index pair after unpacking. The EMotionFX
            // integration remaps blend indices into packed u32s with the first index in the high
            // bits, matching the shader's unpacking, so it must stay false. Importers that feed the
            // raw 16-bit mesh-builder buffer (first index in the low bits), e.g. OzzAnimation,
            // enable this explicitly.
            bool m_useModelJointIndices = false;
        };
    }
}
