/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <Physics/EffekseerEffectCollision.h>

#include <EffekseerInternal.h>

#include <Effekseer.h>
#include <Effekseer/Effekseer.EffectImplemented.h>
#include <Effekseer/Effekseer.EffectNode.h>

#include <cstring>

namespace EffekseerGem
{
    namespace
    {
        constexpr AZ::s32 FirstFormatWithCollision = 1801;

        constexpr AZ::s32 CollisionBlockSize = 40;

        constexpr size_t ExternalCollisionOffset = sizeof(AZ::s32);

        struct NodeCounts
        {
            AZ::u32 m_total = 0;
            AZ::u32 m_externalCollision = 0;
            AZ::s32 m_version = 0;
            bool m_loaded = false;
        };

        NodeCounts CountNodes(const void* data, size_t size)
        {
            NodeCounts counts;

            Effekseer::SettingRef setting = Effekseer::Setting::Create();
            if (!setting)
            {
                return counts;
            }
            setting->SetCoordinateSystem(Effekseer::CoordinateSystem::RH);

            AZStd::vector<AZ::u8> padded = MakePaddedEffectData(data, size);
            Effekseer::EffectRef effect =
                Effekseer::Effect::Create(setting, padded.data(), static_cast<int32_t>(size));
            if (effect == nullptr)
            {
                return counts;
            }

            counts.m_loaded = true;
            counts.m_version = effect->GetVersion();

            auto* root = static_cast<Effekseer::EffectNodeImplemented*>(effect->GetRoot());
            if (root != nullptr)
            {
                root->Traverse(
                    [&counts](Effekseer::EffectNodeImplemented* node)
                    {
                        if (node == nullptr || node->GetType() == Effekseer::EffectNodeType::Root)
                        {
                            return true;
                        }

                        ++counts.m_total;
                        if (node->Collisions.IsSceneCollisionWithExternal)
                        {
                            ++counts.m_externalCollision;
                        }
                        return true;
                    });
            }

            return counts;
        }

        bool FindRuntimeChunk(
            const AZ::u8* data, size_t size, size_t& outBegin, size_t& outEnd, AZStd::string& outError)
        {
            if (size < 16 || memcmp(data, "EFKE", 4) != 0)
            {
                outError = "the buffer is not a compiled .efkefc";
                return false;
            }

            size_t offset = 2 * sizeof(AZ::s32);
            while (offset + 2 * sizeof(AZ::s32) <= size)
            {
                AZ::s32 chunkSize = 0;
                memcpy(&chunkSize, data + offset + sizeof(AZ::s32), sizeof(AZ::s32));
                if (chunkSize < 0)
                {
                    outError = "the .efkefc chunk list is malformed";
                    return false;
                }

                const size_t begin = offset + 2 * sizeof(AZ::s32);
                const size_t end = begin + static_cast<size_t>(chunkSize);
                if (end > size)
                {
                    outError = "the .efkefc chunk list runs past the end of the file";
                    return false;
                }

                if (memcmp(data + offset, "BIN_", 4) == 0)
                {
                    outBegin = begin;
                    outEnd = end;
                    return true;
                }

                offset = end;
            }

            outError = "the .efkefc has no runtime data chunk";
            return false;
        }
    }

    bool EnableSceneCollision(const void* data, size_t size, SceneCollisionPatch& outPatch, AZStd::string& outError)
    {
        outPatch = {};
        outError.clear();

        if (data == nullptr || size == 0)
        {
            outError = "the effect data is empty";
            return false;
        }

        const NodeCounts original = CountNodes(data, size);
        if (!original.m_loaded)
        {
            outError = "Effekseer rejected the buffer (not a compiled .efkefc, or a newer format)";
            return false;
        }

        if (original.m_version < FirstFormatWithCollision)
        {
            outError = AZStd::string::format(
                "the effect is in format version %d, which is older than the %d that first stores collision, so it "
                "has no collision parameters to turn on; re-export it from Effekseer Designer 1.8 or later",
                original.m_version,
                FirstFormatWithCollision);
            return false;
        }

        if (original.m_total == 0)
        {
            outError = "the effect has no nodes, so there is nothing to collide";
            return false;
        }

        size_t chunkBegin = 0;
        size_t chunkEnd = 0;
        if (!FindRuntimeChunk(static_cast<const AZ::u8*>(data), size, chunkBegin, chunkEnd, outError))
        {
            return false;
        }

        AZStd::vector<AZ::u8> patched;
        patched.assign(static_cast<const AZ::u8*>(data), static_cast<const AZ::u8*>(data) + size);

        constexpr AZ::s32 enabled = 1;
        constexpr AZ::s32 disabled = 0;

        AZ::u32 nodesEnabled = original.m_externalCollision;
        AZ::u32 probes = 0;
        for (size_t offset = chunkBegin; offset + CollisionBlockSize <= chunkEnd && nodesEnabled < original.m_total;
             offset += sizeof(AZ::s32))
        {
            AZ::s32 current = 0;
            memcpy(&current, patched.data() + offset + ExternalCollisionOffset, sizeof(current));
            if (current != 0)
            {
                continue;
            }

            memcpy(patched.data() + offset + ExternalCollisionOffset, &enabled, sizeof(enabled));
            ++probes;

            const NodeCounts probe = CountNodes(patched.data(), size);
            if (probe.m_loaded && probe.m_total == original.m_total && probe.m_externalCollision == nodesEnabled + 1)
            {
                ++nodesEnabled;
            }
            else
            {
                memcpy(patched.data() + offset + ExternalCollisionOffset, &disabled, sizeof(disabled));
            }
        }

        if (nodesEnabled != original.m_total)
        {
            outError = AZStd::string::format(
                "only %d of the effect's %d nodes could be given collision after %d probes; the file is not the "
                "layout this patcher expects",
                nodesEnabled,
                original.m_total,
                probes);
            return false;
        }

        outPatch.m_data = AZStd::move(patched);
        outPatch.m_nodeCount = original.m_total;
        outPatch.m_nodesEnabled = nodesEnabled;
        return true;
    }
}
