/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <AzTest/AzTest.h>

#include <AzCore/IO/FileIO.h>
#include <AzCore/std/containers/vector.h>

#include <Asset/EffekseerDependencyScanner.h>
#include <EffekseerTestUtils.h>

#include <algorithm>
#include <filesystem>

TEST(EffekseerDependencyScanner, RejectsEmptyInput)
{
    AZStd::vector<EffekseerGem::EffekseerEffectAsset::Dependency> dependencies;
    AZStd::string error;

    EXPECT_FALSE(EffekseerGem::EffekseerDependencyScanner::Scan(nullptr, 0, dependencies, error));
    EXPECT_FALSE(error.empty());
    EXPECT_TRUE(dependencies.empty());
}

TEST(EffekseerDependencyScanner, RejectsGarbageWithoutCrashing)
{
    AZStd::vector<AZ::u8> garbage = { 'n', 'o', 't', 'a', 'n', 'e', 'f', 'f', 'e', 'c', 't', 0, 1, 2, 3, 4 };

    AZStd::vector<EffekseerGem::EffekseerEffectAsset::Dependency> dependencies;
    AZStd::string error;

    EXPECT_FALSE(EffekseerGem::EffekseerDependencyScanner::Scan(garbage.data(), garbage.size(), dependencies, error));
    EXPECT_FALSE(error.empty());
}

TEST(EffekseerDependencyScanner, LoadsACompiledEffectAndReportsItsReferences)
{
    const AZStd::string path = EffekseerGemTest::FindGemAsset(EffekseerGemTest::SampleEffectPath());
    if (path.empty())
    {
        GTEST_SKIP() << "The gem asset alias is not registered in this test runner, so the sample effect "
                        "cannot be located. The Asset Processor test covers the same code path.";
    }

    AZStd::vector<AZ::u8> bytes;
    ASSERT_TRUE(EffekseerGemTest::ReadFileBytes(path, bytes));
    EXPECT_GT(bytes.size(), 0u);

    AZStd::vector<EffekseerGem::EffekseerEffectAsset::Dependency> dependencies;
    AZStd::string error;
    ASSERT_TRUE(EffekseerGem::EffekseerEffectAsset::Reflect != nullptr);
    ASSERT_TRUE(EffekseerGem::EffekseerDependencyScanner::Scan(bytes.data(), bytes.size(), dependencies, error))
        << error.c_str();

    AZStd::string previousKey;
    for (const EffekseerGem::EffekseerEffectAsset::Dependency& dependency : dependencies)
    {
        EXPECT_FALSE(dependency.m_reference.empty());
        EXPECT_FALSE(dependency.m_kind.empty());
        EXPECT_TRUE(dependency.m_sourcePath.empty());

        AZStd::string key = dependency.m_kind + "|" + dependency.m_reference;
        EXPECT_LE(previousKey, key);
        previousKey = key;
    }
}

TEST(EffekseerDependencyScanner, LoadsEveryBundledSampleEffect)
{
#if defined(EFFEKSEER_GEM_SOURCE_DIR)
    const AZStd::string sampleRoot = AZStd::string(EFFEKSEER_GEM_SOURCE_DIR) + "/Assets/Effekseer/Sample";

    AZStd::vector<AZStd::string> loadable;
    AZStd::vector<AZStd::string> packages;
    std::error_code ec;
    for (const auto& entry : std::filesystem::recursive_directory_iterator(sampleRoot.c_str(), ec))
    {
        if (!entry.is_regular_file())
        {
            continue;
        }
        const AZStd::string extension = entry.path().extension().generic_string().c_str();
        if (extension == ".efkefc" || extension == ".efk")
        {
            loadable.push_back(entry.path().generic_string().c_str());
        }
        else if (extension == ".efkpkg")
        {
            packages.push_back(entry.path().generic_string().c_str());
        }
    }
    std::sort(loadable.begin(), loadable.end());

    if (loadable.empty())
    {
        GTEST_SKIP() << "The bundled Sample directory was not found at " << sampleRoot.c_str();
    }

    for (const AZStd::string& file : loadable)
    {
        AZStd::vector<AZ::u8> bytes;
        ASSERT_TRUE(EffekseerGemTest::ReadFileBytes(file, bytes)) << file.c_str();

        AZStd::vector<EffekseerGem::EffekseerEffectAsset::Dependency> dependencies;
        AZStd::string error;
        EXPECT_TRUE(EffekseerGem::EffekseerDependencyScanner::Scan(bytes.data(), bytes.size(), dependencies, error))
            << file.c_str() << " - " << error.c_str();
    }

    for (const AZStd::string& file : packages)
    {
        AZStd::vector<AZ::u8> bytes;
        ASSERT_TRUE(EffekseerGemTest::ReadFileBytes(file, bytes)) << file.c_str();

        AZStd::vector<EffekseerGem::EffekseerEffectAsset::Dependency> dependencies;
        AZStd::string error;
        EXPECT_FALSE(EffekseerGem::EffekseerDependencyScanner::Scan(bytes.data(), bytes.size(), dependencies, error))
            << file.c_str();
        EXPECT_NE(error.find("efkpkg"), AZStd::string::npos) << error.c_str();
    }
#else
    GTEST_SKIP() << "EFFEKSEER_GEM_SOURCE_DIR is not defined for this test target";
#endif
}
