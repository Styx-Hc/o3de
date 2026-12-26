/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <AzTest/AzTest.h>

#include <Effekseer/EffekseerEffectAsset.h>

#include <AzCore/IO/ByteContainerStream.h>
#include <AzCore/IO/FileIO.h>
#include <AzCore/Serialization/Utils.h>

namespace
{
    EffekseerGem::EffekseerEffectAsset::Dependency MakeDependency(
        const char* reference, const char* sourcePath, const char* kind)
    {
        EffekseerGem::EffekseerEffectAsset::Dependency dependency;
        dependency.m_reference = reference;
        dependency.m_sourcePath = sourcePath;
        dependency.m_kind = kind;
        return dependency;
    }
}

TEST(EffekseerEffectAsset, ResolvesReferencesCaseInsensitively)
{
    EffekseerGem::EffekseerEffectAsset asset;
    asset.m_dependencies.push_back(MakeDependency("Textures/Spark.PNG", "Effects/Spark/Textures/Spark.PNG", "texture"));

    EXPECT_EQ(asset.ResolveDependency("Textures/Spark.PNG"), "Effects/Spark/Textures/Spark.PNG");
    EXPECT_EQ(asset.ResolveDependency("Textures\\Spark.PNG"), "Effects/Spark/Textures/Spark.PNG");
    EXPECT_EQ(asset.ResolveDependency("textures/spark.png"), "Effects/Spark/Textures/Spark.PNG");
    EXPECT_TRUE(asset.ResolveDependency("Textures/Missing.png").empty());
}

TEST(EffekseerEffectAsset, FiltersDependenciesByKind)
{
    EffekseerGem::EffekseerEffectAsset asset;
    asset.m_dependencies.push_back(MakeDependency("a.png", "Effects/a.png", "texture"));
    asset.m_dependencies.push_back(MakeDependency("b.png", "Effects/b.png", "normal"));
    asset.m_dependencies.push_back(MakeDependency("c.efkmodel", "Effects/c.efkmodel", "model"));
    asset.m_dependencies.push_back(MakeDependency("d.efkmat", "Effects/d.efkmat", "material"));

    EXPECT_EQ(asset.GetDependenciesOfKind("texture").size(), 2u);
    EXPECT_EQ(asset.GetDependenciesOfKind("model").size(), 1u);
    EXPECT_EQ(asset.GetDependenciesOfKind("material").size(), 1u);
    EXPECT_EQ(asset.GetDependenciesOfKind("sound").size(), 0u);
}
