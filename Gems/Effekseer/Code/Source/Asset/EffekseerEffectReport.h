/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#pragma once

#include <Effekseer/EffekseerEffectAsset.h>

#include <AzCore/base.h>
#include <AzCore/std/containers/vector.h>
#include <AzCore/std/string/string.h>

namespace EffekseerGem
{
    struct EffekseerReportNode
    {
        AZStd::string m_kind;

        AZ::s32 m_depth = 0;

        bool m_rendered = true;

        AZStd::string m_reason;
    };

    struct EffekseerEffectReport
    {
        AZStd::vector<EffekseerReportNode> m_nodes;
        AZStd::vector<EffekseerEffectAsset::Dependency> m_dependencies;

        AZ::u32 m_spriteCount = 0;
        AZ::u32 m_ribbonCount = 0;
        AZ::u32 m_ringCount = 0;
        AZ::u32 m_trackCount = 0;
        AZ::u32 m_modelCount = 0;

        AZ::u32 m_renderedNodeCount = 0;
        AZ::u32 m_unsupportedNodeCount = 0;

        bool m_hasMaterials = false;
        bool m_hasGpuParticles = false;
        bool m_hasDistortion = false;
        bool m_hasSoftParticles = false;
        bool m_hasSound = false;
        bool m_hasCurves = false;

        bool m_hasUVDistortion = false;
        bool m_hasBlendTexture = false;
        bool m_hasAlphaCutoff = false;
        bool m_hasEdgeFalloff = false;

        AZStd::string ToJson() const;

        AZStd::string ToSummary() const;

        AZStd::vector<AZStd::string> GetMissingFeatures() const;
    };

    bool BuildEffectReport(
        const void* effectData, size_t effectDataSize, EffekseerEffectReport& outReport, AZStd::string& outError);
}
