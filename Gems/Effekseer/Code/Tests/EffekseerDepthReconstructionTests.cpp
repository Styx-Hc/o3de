/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <AzTest/AzTest.h>

#include <Rendering/EffekseerDepthReconstruction.h>

namespace
{
    float Reconstruct(float storedDepth, const EffekseerRenderer::DepthReconstructionParameter& p)
    {
        const float zs = storedDepth * p.DepthBufferScale + p.DepthBufferOffset;
        return (zs * p.ProjectionMatrix44 - p.ProjectionMatrix34) /
            (p.ProjectionMatrix33 - zs * p.ProjectionMatrix43);
    }

    using StorageFn = float (*)(float nearClip, float farClip, float viewDistance);

    void CheckRoundTrip(float nearClip, float farClip, bool reversed, StorageFn storage, const char* convention)
    {
        const EffekseerRenderer::DepthReconstructionParameter p =
            EffekseerGem::ComputeDepthReconstruction(nearClip, farClip, reversed);
        const float viewDistances[] = {
            nearClip * 1.0001f,
            nearClip * 1.01f,
            nearClip * 2.0f,
            (nearClip + farClip) * 0.5f,
            farClip * 0.9f,
            farClip * 0.999f
        };
        for (const float vd : viewDistances)
        {
            const float d = storage(nearClip, farClip, vd);
            EXPECT_NEAR(Reconstruct(d, p), vd, vd * 1e-4f)
                << "convention: " << convention << ", near=" << nearClip << ", far=" << farClip
                << ", viewDistance=" << vd;
        }
    }
}

TEST(EffekseerDepthReconstruction, ReversedBranchRoundTripsViewDistance)
{
    CheckRoundTrip(1.0f, 1000.0f, true, [](float n, float, float vd) { return n / vd; }, "d = near/vd");
    CheckRoundTrip(10.0f, 5000.0f, true, [](float n, float, float vd) { return n / vd; }, "d = near/vd");
}

TEST(EffekseerDepthReconstruction, NonReversedBranchRoundTripsViewDistance)
{
    CheckRoundTrip(1.0f, 1000.0f, false,
        [](float n, float f, float vd) { return (f / (f - n)) * (1.0f - n / vd); },
        "standard window depth: d = (far/(far-near))*(1-near/vd)");
    CheckRoundTrip(10.0f, 5000.0f, false,
        [](float n, float f, float vd) { return (f / (f - n)) * (1.0f - n / vd); },
        "standard window depth: d = (far/(far-near))*(1-near/vd)");
}
