/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#pragma once

#include <AzCore/base.h>
#include <AzCore/std/containers/vector.h>
#include <AzCore/std/string/string.h>

namespace EffekseerGem
{
    struct EfkPackageFile
    {
        AZStd::string m_path;
        AZStd::vector<AZ::u8> m_bytes;
    };

    bool ExtractEfkPackage(
        const void* data, size_t size, AZStd::vector<EfkPackageFile>& outFiles, AZStd::string& outError);

    bool WriteEfkPackageFiles(
        const AZStd::vector<EfkPackageFile>& files,
        const AZStd::string& destinationRoot,
        AZStd::vector<AZStd::string>& outWritten,
        AZStd::string& outError);

    bool LooksLikeZipArchive(const void* data, size_t size);
}
