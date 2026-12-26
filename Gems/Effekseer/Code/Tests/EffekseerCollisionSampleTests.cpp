/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <AzTest/AzTest.h>

#include <AzCore/std/containers/vector.h>
#include <AzCore/std/string/string.h>

#include <Physics/EffekseerEffectCollision.h>

#include <EffekseerTestUtils.h>

#include <cstring>
#include <fstream>

namespace EffekseerGem
{
    namespace
    {
        constexpr const char* SourceSample = "Effekseer/Sample/00_Basic/Simple_Sprite_Directional.efkefc";
        constexpr const char* CollisionSample = "Effekseer/Sample/00_Basic/Collision_Sprite_Directional.efkefc";

        constexpr const char* LegacySample = "Effekseer/Sample/00_Basic/Simple_Ring_Shape1.efkefc";

        bool ReadAsset(const char* assetRelativePath, AZStd::vector<AZ::u8>& outBytes)
        {
            const AZStd::string path = EffekseerGemTest::FindGemAsset(assetRelativePath);
            return !path.empty() && EffekseerGemTest::ReadFileBytes(path, outBytes);
        }

        int WriteAsset(const AZStd::string& path, const AZStd::vector<AZ::u8>& bytes)
        {
            std::ofstream out(path.c_str(), std::ios::binary | std::ios::trunc);
            if (!out.is_open())
            {
                return 1;
            }

            out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
            out.close();
            return out.good() ? 0 : 2;
        }

    }

    class EffekseerCollisionSampleTests : public ::testing::Test
    {
    };

    TEST_F(EffekseerCollisionSampleTests, TheCollisionSampleIsExactlyWhatPatchingItsSourceProduces)
    {
        AZStd::vector<AZ::u8> source;
        AZStd::vector<AZ::u8> sample;
        if (!ReadAsset(SourceSample, source) || !ReadAsset(CollisionSample, sample))
        {
            GTEST_SKIP() << "the sample effects are not reachable from this test executable";
        }

        SceneCollisionPatch patch = {};
        AZStd::string error;
        ASSERT_TRUE(EnableSceneCollision(source.data(), source.size(), patch, error)) << error.c_str();
        EXPECT_GT(patch.m_nodeCount, 0u);
        EXPECT_EQ(patch.m_nodesEnabled, patch.m_nodeCount);

        ASSERT_EQ(patch.m_data.size(), sample.size());
        EXPECT_EQ(memcmp(patch.m_data.data(), sample.data(), sample.size()), 0)
            << "the committed sample is not what the patcher produces; regenerate it with the "
               "EffekseerCollisionSampleRegenerate suite (see its comment)";
    }

    TEST_F(EffekseerCollisionSampleTests, PatchingASampleThatAlreadyCollidesChangesNothing)
    {
        AZStd::vector<AZ::u8> sample;
        if (!ReadAsset(CollisionSample, sample))
        {
            GTEST_SKIP() << "the collision sample is not reachable from this test executable";
        }

        SceneCollisionPatch patch = {};
        AZStd::string error;
        ASSERT_TRUE(EnableSceneCollision(sample.data(), sample.size(), patch, error)) << error.c_str();

        EXPECT_EQ(patch.m_nodesEnabled, patch.m_nodeCount);
        ASSERT_EQ(patch.m_data.size(), sample.size());
        EXPECT_EQ(memcmp(patch.m_data.data(), sample.data(), sample.size()), 0);
    }

    TEST_F(EffekseerCollisionSampleTests, TheSourceSampleHasNothingToCollideUntilItIsPatched)
    {
        AZStd::vector<AZ::u8> source;
        if (!ReadAsset(SourceSample, source))
        {
            GTEST_SKIP() << "the source sample is not reachable from this test executable";
        }

        SceneCollisionPatch patch = {};
        AZStd::string error;
        ASSERT_TRUE(EnableSceneCollision(source.data(), source.size(), patch, error)) << error.c_str();

        ASSERT_EQ(patch.m_data.size(), source.size());
        EXPECT_NE(memcmp(patch.m_data.data(), source.data(), source.size()), 0);
    }

    TEST_F(EffekseerCollisionSampleTests, AnEffectOlderThanCollisionIsRefusedWithAReason)
    {
        AZStd::vector<AZ::u8> legacy;
        if (!ReadAsset(LegacySample, legacy))
        {
            GTEST_SKIP() << "the legacy sample is not reachable from this test executable";
        }

        SceneCollisionPatch patch = {};
        AZStd::string error;
        EXPECT_FALSE(EnableSceneCollision(legacy.data(), legacy.size(), patch, error));
        EXPECT_NE(error.find("Designer 1.8"), AZStd::string::npos) << error.c_str();
        EXPECT_TRUE(patch.m_data.empty());
    }

    TEST_F(EffekseerCollisionSampleTests, WithoutEffectDataThereIsNothingToPatch)
    {
        SceneCollisionPatch patch = {};
        AZStd::string error;
        EXPECT_FALSE(EnableSceneCollision(nullptr, 0, patch, error));
        EXPECT_FALSE(error.empty());

        const char notAnEffect[] = "this is not an effect";
        EXPECT_FALSE(EnableSceneCollision(notAnEffect, sizeof(notAnEffect) - 1, patch, error));
        EXPECT_FALSE(error.empty());
    }

    class EffekseerCollisionSampleRegenerate : public ::testing::Test
    {
    };

    TEST_F(EffekseerCollisionSampleRegenerate, DISABLED_WritesTheCollisionSampleFromItsSource)
    {
        const AZStd::string sourcePath = EffekseerGemTest::FindGemAsset(SourceSample);
        const AZStd::string samplePath = EffekseerGemTest::FindGemAsset(CollisionSample);
        ASSERT_FALSE(sourcePath.empty()) << SourceSample << " is missing";
        ASSERT_FALSE(samplePath.empty())
            << CollisionSample << " is missing; create it empty first, the lookup only returns files that exist";

        AZStd::vector<AZ::u8> source;
        ASSERT_TRUE(ReadAsset(SourceSample, source));

        SceneCollisionPatch patch = {};
        AZStd::string error;
        ASSERT_TRUE(EnableSceneCollision(source.data(), source.size(), patch, error)) << error.c_str();

        int status = WriteAsset(samplePath, patch.m_data);
        if (status != 0)
        {
            const AZStd::string fallback = "Collision_Sprite_Directional.efkefc";
            ASSERT_EQ(WriteAsset(fallback, patch.m_data), 0)
                << "neither " << samplePath.c_str() << " nor " << fallback.c_str() << " could be written";
            GTEST_SKIP() << "the source tree refused the write; the sample landed next to the executable as "
                         << fallback.c_str() << " - copy it over " << CollisionSample;
        }
    }
}
