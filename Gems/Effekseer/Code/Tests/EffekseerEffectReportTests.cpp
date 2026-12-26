/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <AzTest/AzTest.h>

#include <Asset/EffekseerEffectReport.h>
#include <EffekseerTestUtils.h>

#include <AzCore/std/containers/vector.h>

namespace
{
    bool LoadSample(const char* assetPath, AZStd::vector<AZ::u8>& outBytes, AZStd::string& outPath)
    {
        outPath = EffekseerGemTest::FindGemAsset(assetPath);
        if (outPath.empty())
        {
            return false;
        }
        return EffekseerGemTest::ReadFileBytes(outPath, outBytes);
    }
}

TEST(EffekseerEffectReport, RejectsEmptyInput)
{
    EffekseerGem::EffekseerEffectReport report;
    AZStd::string error;

    EXPECT_FALSE(EffekseerGem::BuildEffectReport(nullptr, 0, report, error));
    EXPECT_FALSE(error.empty());

    const AZ::u8 garbage[] = { 'N', 'O', 'T', 'A', 'N', 'E', 'F', 'K' };
    error.clear();
    EXPECT_FALSE(EffekseerGem::BuildEffectReport(garbage, sizeof(garbage), report, error));
    EXPECT_FALSE(error.empty());
}

TEST(EffekseerEffectReport, ReportsARingEffectTree)
{
    AZStd::vector<AZ::u8> bytes;
    AZStd::string path;
    if (!LoadSample("Effekseer/Sample/00_Basic/Simple_Ring_Shape1.efkefc", bytes, path))
    {
        GTEST_SKIP() << "The sample effect is not available in this test runner.";
    }

    EffekseerGem::EffekseerEffectReport report;
    AZStd::string error;
    ASSERT_TRUE(EffekseerGem::BuildEffectReport(bytes.data(), bytes.size(), report, error)) << error.c_str();

    EXPECT_GT(report.m_nodes.size(), 0u);
    EXPECT_GE(report.m_ringCount, 1u);
    EXPECT_GT(report.m_renderedNodeCount, 0u);
    EXPECT_EQ(report.m_renderedNodeCount + report.m_unsupportedNodeCount, static_cast<AZ::u32>(report.m_nodes.size()));
    for (const EffekseerGem::EffekseerReportNode& node : report.m_nodes)
    {
        EXPECT_FALSE(node.m_kind.empty());
        if (!node.m_rendered)
        {
            EXPECT_FALSE(node.m_reason.empty());
        }
    }
}

TEST(EffekseerEffectReport, ReportsModelAndMaterialFeatures)
{
    AZStd::vector<AZ::u8> modelBytes;
    AZStd::string modelPath;
    if (!LoadSample("Effekseer/Sample/00_Basic/Simple_Model_UV.efkefc", modelBytes, modelPath))
    {
        GTEST_SKIP() << "The sample model effect is not available in this test runner.";
    }

    EffekseerGem::EffekseerEffectReport modelReport;
    AZStd::string error;
    ASSERT_TRUE(EffekseerGem::BuildEffectReport(modelBytes.data(), modelBytes.size(), modelReport, error)) << error.c_str();
    EXPECT_GE(modelReport.m_modelCount, 1u);
    EXPECT_TRUE(modelReport.m_nodes.size() > 0);

    AZStd::vector<AZ::u8> materialBytes;
    AZStd::string materialPath;
    if (!LoadSample("Effekseer/Sample/00_MaterialBasic/Unlit.efkefc", materialBytes, materialPath))
    {
        GTEST_SKIP() << "The sample material effect is not available in this test runner.";
    }

    EffekseerGem::EffekseerEffectReport materialReport;
    error.clear();
    ASSERT_TRUE(EffekseerGem::BuildEffectReport(materialBytes.data(), materialBytes.size(), materialReport, error))
        << error.c_str();
    EXPECT_TRUE(materialReport.m_hasMaterials);
}

TEST(EffekseerEffectReport, JsonAndSummaryAreStable)
{
    AZStd::vector<AZ::u8> bytes;
    AZStd::string path;
    if (!LoadSample("Effekseer/Sample/00_Basic/Simple_Ring_Shape1.efkefc", bytes, path))
    {
        GTEST_SKIP() << "The sample effect is not available in this test runner.";
    }

    EffekseerGem::EffekseerEffectReport report;
    AZStd::string error;
    ASSERT_TRUE(EffekseerGem::BuildEffectReport(bytes.data(), bytes.size(), report, error)) << error.c_str();

    const AZStd::string json = report.ToJson();
    EXPECT_NE(json.find("\"nodes\""), AZStd::string::npos);
    EXPECT_NE(json.find("\"counts\""), AZStd::string::npos);
    EXPECT_NE(json.find("\"features\""), AZStd::string::npos);
    EXPECT_NE(json.find("\"dependencies\""), AZStd::string::npos);
    EXPECT_NE(json.find("\"uvDistortion\""), AZStd::string::npos);
    EXPECT_NE(json.find("\"blendTexture\""), AZStd::string::npos);
    EXPECT_NE(json.find("\"alphaCutoff\""), AZStd::string::npos);
    EXPECT_NE(json.find("\"edgeFalloff\""), AZStd::string::npos);
    EXPECT_FALSE(report.m_hasUVDistortion);
    EXPECT_FALSE(report.m_hasBlendTexture);
    EXPECT_FALSE(report.m_hasAlphaCutoff);
    EXPECT_FALSE(report.m_hasEdgeFalloff);
    EXPECT_EQ(json, report.ToJson());

    const AZStd::string summary = report.ToSummary();
    EXPECT_NE(summary.find("drawn"), AZStd::string::npos);
    EXPECT_FALSE(summary.empty());
}
