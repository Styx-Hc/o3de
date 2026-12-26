/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#pragma once

#include <EffekseerRendererCommon/EffekseerRenderer.Renderer.h>

namespace EffekseerGem
{
    inline EffekseerRenderer::DepthReconstructionParameter ComputeDepthReconstruction(
        float nearClip, float farClip, bool depthIsReversed)
    {
        EffekseerRenderer::DepthReconstructionParameter reconstruction;
        reconstruction.DepthBufferScale = 1.0f;
        reconstruction.DepthBufferOffset = 0.0f;
        if (depthIsReversed)
        {
            reconstruction.ProjectionMatrix33 = 0.0f;
            reconstruction.ProjectionMatrix34 = -nearClip;
            reconstruction.ProjectionMatrix43 = -1.0f;
            reconstruction.ProjectionMatrix44 = 0.0f;
        }
        else
        {
            reconstruction.ProjectionMatrix33 = farClip;
            reconstruction.ProjectionMatrix34 = -nearClip * farClip;
            reconstruction.ProjectionMatrix43 = farClip - nearClip;
            reconstruction.ProjectionMatrix44 = 0.0f;
        }
        return reconstruction;
    }
}
