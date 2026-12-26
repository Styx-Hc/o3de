/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <Asset/EffekseerEffectReport.h>

#include <Asset/EffekseerDependencyScanner.h>
#include <EffekseerInternal.h>

#include <Effekseer.h>
#include <Effekseer/Effekseer.EffectImplemented.h>
#include <Effekseer/Effekseer.EffectNode.h>

#include <AzCore/std/string/string.h>

#include <cstring>

namespace EffekseerGem
{
    namespace
    {
        const char* NodeKindName(Effekseer::EffectNodeType type)
        {
            switch (type)
            {
            case Effekseer::EffectNodeType::Sprite:
                return "Sprite";
            case Effekseer::EffectNodeType::Ribbon:
                return "Ribbon";
            case Effekseer::EffectNodeType::Ring:
                return "Ring";
            case Effekseer::EffectNodeType::Model:
                return "Model";
            case Effekseer::EffectNodeType::Track:
                return "Track";
            default:
                return "None";
            }
        }

        void AppendJsonString(AZStd::string& out, const AZStd::string& value)
        {
            out += '"';
            for (const char character : value)
            {
                switch (character)
                {
                case '"':
                    out += "\\\"";
                    break;
                case '\\':
                    out += "\\\\";
                    break;
                case '\n':
                    out += "\\n";
                    break;
                case '\r':
                    out += "\\r";
                    break;
                case '\t':
                    out += "\\t";
                    break;
                default:
                    out += character;
                    break;
                }
            }
            out += '"';
        }

        class ReportGpuParticleResource final : public Effekseer::GpuParticles::Resource
        {
        public:
            explicit ReportGpuParticleResource(const Effekseer::GpuParticles::ParamSet& paramSet)
                : m_paramSet(paramSet)
            {
            }

            const Effekseer::GpuParticles::ParamSet& GetParamSet() const override
            {
                return m_paramSet;
            }

        private:
            Effekseer::GpuParticles::ParamSet m_paramSet;
        };

        class ReportGpuParticleFactory final : public Effekseer::GpuParticleFactory
        {
        public:
            Effekseer::GpuParticles::ResourceRef CreateResource(
                const Effekseer::GpuParticles::ParamSet& paramSet, const Effekseer::Effect*) override
            {
                return Effekseer::MakeRefPtr<ReportGpuParticleResource>(paramSet);
            }
        };

        void FillFromEffect(Effekseer::Effect& effect, EffekseerEffectReport& report)
        {
            report.m_hasMaterials = effect.GetMaterialCount() > 0;
            report.m_hasSound = effect.GetWaveCount() > 0;
            report.m_hasCurves = effect.GetCurveCount() > 0;

            auto* root = static_cast<Effekseer::EffectNodeImplemented*>(effect.GetRoot());
            if (root == nullptr)
            {
                return;
            }

            root->Traverse(
                [&report](Effekseer::EffectNodeImplemented* node)
                {
                    if (node == nullptr || node->GetType() == Effekseer::EffectNodeType::Root)
                    {
                        return true;
                    }

                    EffekseerReportNode entry;
                    entry.m_kind = NodeKindName(node->GetType());
                    entry.m_depth = node->GetGeneration();

                    const Effekseer::RendererMaterialType materialType =
                        node->RendererCommon.BasicParameter.MaterialType;
                    const bool gpuParticles = node->GpuParticlesResource != nullptr;
                    const bool supportedKind = node->GetType() == Effekseer::EffectNodeType::Sprite ||
                        node->GetType() == Effekseer::EffectNodeType::Ribbon ||
                        node->GetType() == Effekseer::EffectNodeType::Ring ||
                        node->GetType() == Effekseer::EffectNodeType::Track ||
                        node->GetType() == Effekseer::EffectNodeType::Model;
                    const bool supportedMaterial = materialType == Effekseer::RendererMaterialType::Default ||
                        materialType == Effekseer::RendererMaterialType::Lighting ||
                        materialType == Effekseer::RendererMaterialType::File ||
                        materialType == Effekseer::RendererMaterialType::BackDistortion;

                    entry.m_rendered = node->IsRendered && supportedKind && supportedMaterial;
                    if (entry.m_rendered)
                    {
                        ++report.m_renderedNodeCount;
                    }
                    else
                    {
                        if (!node->IsRendered)
                        {
                            entry.m_reason = "hidden in the effect";
                        }
                        else
                        {
                            entry.m_reason = "node type is not drawn by this release";
                        }
                        ++report.m_unsupportedNodeCount;
                    }

                    switch (node->GetType())
                    {
                    case Effekseer::EffectNodeType::Sprite:
                        ++report.m_spriteCount;
                        break;
                    case Effekseer::EffectNodeType::Ribbon:
                        ++report.m_ribbonCount;
                        break;
                    case Effekseer::EffectNodeType::Ring:
                        ++report.m_ringCount;
                        break;
                    case Effekseer::EffectNodeType::Track:
                        ++report.m_trackCount;
                        break;
                    case Effekseer::EffectNodeType::Model:
                        ++report.m_modelCount;
                        break;
                    default:
                        break;
                    }

                    if (materialType == Effekseer::RendererMaterialType::File)
                    {
                        report.m_hasMaterials = true;
                    }
                    if (materialType == Effekseer::RendererMaterialType::BackDistortion)
                    {
                        report.m_hasDistortion = true;
                    }
                    if (gpuParticles)
                    {
                        report.m_hasGpuParticles = true;
                    }

                    const Effekseer::NodeRendererBasicParameter& basic = node->RendererCommon.BasicParameter;
                    if (basic.SoftParticleDistanceFar != 0.0f || basic.SoftParticleDistanceNear != 0.0f ||
                        basic.SoftParticleDistanceNearOffset != 0.0f)
                    {
                        report.m_hasSoftParticles = true;
                    }

                    if (basic.TextureIndexes[static_cast<size_t>(Effekseer::RendererTextureType::UVDistortion)] >= 0)
                    {
                        report.m_hasUVDistortion = true;
                    }
                    if (basic.TextureBlendType != -1)
                    {
                        report.m_hasBlendTexture = true;
                    }
                    if (basic.IsAlphaCutoffEnabled)
                    {
                        report.m_hasAlphaCutoff = true;
                    }
                    if (basic.EdgeThreshold != 0.0f)
                    {
                        report.m_hasEdgeFalloff = true;
                    }

                    report.m_nodes.push_back(AZStd::move(entry));
                    return true;
                });
        }
    }

    AZStd::vector<AZStd::string> EffekseerEffectReport::GetMissingFeatures() const
    {
        AZStd::vector<AZStd::string> missing;
        return missing;
    }

    AZStd::string EffekseerEffectReport::ToSummary() const
    {
        AZStd::string summary = AZStd::string::format(
            "%u node(s) (%u sprite, %u ribbon, %u ring, %u track, %u model), %u drawn, %u not drawn",
            static_cast<unsigned>(m_nodes.size()),
            static_cast<unsigned>(m_spriteCount),
            static_cast<unsigned>(m_ribbonCount),
            static_cast<unsigned>(m_ringCount),
            static_cast<unsigned>(m_trackCount),
            static_cast<unsigned>(m_modelCount),
            static_cast<unsigned>(m_renderedNodeCount),
            static_cast<unsigned>(m_unsupportedNodeCount));

        AZStd::string features;
        const auto appendFeature = [&features](const char* name)
        {
            if (!features.empty())
            {
                features += ", ";
            }
            features += name;
        };
        if (m_hasMaterials)
        {
            appendFeature("materials");
        }
        if (m_hasCurves)
        {
            appendFeature("curves");
        }
        if (m_hasSound)
        {
            appendFeature("sound");
        }
        if (m_hasUVDistortion)
        {
            appendFeature("uv distortion");
        }
        if (m_hasBlendTexture)
        {
            appendFeature("blend texture");
        }
        if (m_hasAlphaCutoff)
        {
            appendFeature("alpha cutoff");
        }
        if (m_hasEdgeFalloff)
        {
            appendFeature("edge falloff");
        }
        if (!features.empty())
        {
            summary += "; features: ";
            summary += features;
        }

        const AZStd::vector<AZStd::string> missing = GetMissingFeatures();
        if (!missing.empty())
        {
            summary += "; not drawn: ";
            for (size_t index = 0; index < missing.size(); ++index)
            {
                if (index > 0)
                {
                    summary += ", ";
                }
                summary += missing[index];
            }
        }
        return summary;
    }

    AZStd::string EffekseerEffectReport::ToJson() const
    {
        AZStd::string json = "{\n  \"nodes\": [";
        for (size_t index = 0; index < m_nodes.size(); ++index)
        {
            const EffekseerReportNode& node = m_nodes[index];
            json += index == 0 ? "\n    " : ",\n    ";
            json += "{\"kind\":";
            AppendJsonString(json, node.m_kind);
            json += AZStd::string::format(",\"depth\":%d,\"rendered\":%s", node.m_depth, node.m_rendered ? "true" : "false");
            if (!node.m_rendered && !node.m_reason.empty())
            {
                json += ",\"reason\":";
                AppendJsonString(json, node.m_reason);
            }
            json += "}";
        }
        json += m_nodes.empty() ? "],\n" : "\n  ],\n";

        json += AZStd::string::format(
            "  \"counts\": {\"sprite\":%u,\"ribbon\":%u,\"ring\":%u,\"track\":%u,\"model\":%u},\n"
            "  \"rendered\": %u,\n  \"unsupported\": %u,\n",
            static_cast<unsigned>(m_spriteCount),
            static_cast<unsigned>(m_ribbonCount),
            static_cast<unsigned>(m_ringCount),
            static_cast<unsigned>(m_trackCount),
            static_cast<unsigned>(m_modelCount),
            static_cast<unsigned>(m_renderedNodeCount),
            static_cast<unsigned>(m_unsupportedNodeCount));

        json += AZStd::string::format(
            "  \"features\": {\"materials\":%s,\"curves\":%s,\"sound\":%s,\"gpuParticles\":%s,"
            "\"distortion\":%s,\"softParticles\":%s,\"uvDistortion\":%s,\"blendTexture\":%s,"
            "\"alphaCutoff\":%s,\"edgeFalloff\":%s},\n",
            m_hasMaterials ? "true" : "false",
            m_hasCurves ? "true" : "false",
            m_hasSound ? "true" : "false",
            m_hasGpuParticles ? "true" : "false",
            m_hasDistortion ? "true" : "false",
            m_hasSoftParticles ? "true" : "false",
            m_hasUVDistortion ? "true" : "false",
            m_hasBlendTexture ? "true" : "false",
            m_hasAlphaCutoff ? "true" : "false",
            m_hasEdgeFalloff ? "true" : "false");

        json += "  \"missing\": [";
        const AZStd::vector<AZStd::string> missing = GetMissingFeatures();
        for (size_t index = 0; index < missing.size(); ++index)
        {
            if (index > 0)
            {
                json += ", ";
            }
            AppendJsonString(json, missing[index]);
        }
        json += "],\n";

        json += "  \"dependencies\": [";
        for (size_t index = 0; index < m_dependencies.size(); ++index)
        {
            const EffekseerEffectAsset::Dependency& dependency = m_dependencies[index];
            json += index == 0 ? "\n    " : ",\n    ";
            json += "{\"kind\":";
            AppendJsonString(json, dependency.m_kind);
            json += ",\"reference\":";
            AppendJsonString(json, dependency.m_reference);
            json += "}";
        }
        json += m_dependencies.empty() ? "]\n}\n" : "\n  ]\n}\n";
        return json;
    }

    bool BuildEffectReport(
        const void* effectData, size_t effectDataSize, EffekseerEffectReport& outReport, AZStd::string& outError)
    {
        outReport = {};
        outError.clear();

        if (effectData == nullptr || effectDataSize == 0)
        {
            outError = "the effect data is empty";
            return false;
        }

        Effekseer::SettingRef setting = Effekseer::Setting::Create();
        if (!setting)
        {
            outError = "Effekseer::Setting::Create failed";
            return false;
        }
        setting->SetCoordinateSystem(Effekseer::CoordinateSystem::RH);

        setting->SetGpuParticleFactory(Effekseer::MakeRefPtr<ReportGpuParticleFactory>());

        AZStd::vector<AZ::u8> padded = MakePaddedEffectData(effectData, effectDataSize);
        Effekseer::EffectRef effect =
            Effekseer::Effect::Create(setting, padded.data(), static_cast<int32_t>(effectDataSize));
        if (effect == nullptr)
        {
            outError = "Effekseer::Effect::Create rejected the buffer (not a compiled .efkefc, or a newer format)";
            return false;
        }

        FillFromEffect(*effect.Get(), outReport);

        AZStd::string dependencyError;
        if (!EffekseerDependencyScanner::Scan(effectData, effectDataSize, outReport.m_dependencies, dependencyError))
        {
            outError = dependencyError;
            return false;
        }

        effect.Reset();
        setting.Reset();
        return true;
    }
}
