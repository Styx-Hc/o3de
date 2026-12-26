/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#pragma once

#include <Effekseer/EffekseerEffectAsset.h>

#include <AzCore/std/string/string.h>

namespace EffekseerGem
{
    class EffekseerDependencyScanner
    {
    public:
        static bool Scan(
            const void* effectData,
            size_t effectDataSize,
            AZStd::vector<EffekseerEffectAsset::Dependency>& outDependencies,
            AZStd::string& outError);
    };
}
