/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <AzTest/AzTest.h>

#include <Asset/EffekseerEffectReport.h>

#include <AzCore/std/string/string.h>

#include <fstream>
#include <filesystem>
#include <iterator>
#include <vector>

TEST(EffekseerEffectReport, EveryShippedEffectLoads)
{
#if defined(EFFEKSEER_GEM_SOURCE_DIR)
    const std::filesystem::path sampleRoot =
        std::filesystem::path(EFFEKSEER_GEM_SOURCE_DIR) / "Assets" / "Effekseer" / "Sample";
    if (!std::filesystem::exists(sampleRoot))
    {
        GTEST_SKIP() << "the gem source tree is not available in this test runner";
    }

    std::vector<std::string> failures;
    int effectCount = 0;

    for (const auto& entry : std::filesystem::recursive_directory_iterator(sampleRoot))
    {
        if (!entry.is_regular_file())
        {
            continue;
        }

        const std::string extension = entry.path().extension().string();
        if (extension != ".efkefc" && extension != ".efk")
        {
            continue;
        }

        ++effectCount;
        std::ifstream stream(entry.path(), std::ios::binary);
        if (!stream)
        {
            failures.push_back(entry.path().string() + ": could not open");
            continue;
        }
        const std::vector<char> raw((std::istreambuf_iterator<char>(stream)), std::istreambuf_iterator<char>());

        EffekseerGem::EffekseerEffectReport report;
        AZStd::string error;
        if (!EffekseerGem::BuildEffectReport(raw.data(), raw.size(), report, error))
        {
            failures.push_back(entry.path().filename().string() + ": " + error.c_str());
            continue;
        }

        if (report.m_nodes.empty())
        {
            failures.push_back(entry.path().filename().string() + ": loaded but reported no nodes");
        }
    }

    EXPECT_GT(effectCount, 30) << "the sample sweep found suspiciously few effects";
    for (const std::string& failure : failures)
    {
        ADD_FAILURE() << failure;
    }
#else
    GTEST_SKIP() << "EFFEKSEER_GEM_SOURCE_DIR is not defined in this build";
#endif
}
