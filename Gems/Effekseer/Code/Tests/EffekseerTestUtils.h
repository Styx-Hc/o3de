/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#pragma once

#include <AzCore/IO/FileIO.h>
#include <AzCore/IO/Path/Path.h>
#include <AzCore/Serialization/SerializeContext.h>
#include <AzCore/Utils/Utils.h>
#include <AzCore/std/containers/vector.h>
#include <AzCore/std/string/string.h>

namespace EffekseerGemTest
{
    inline AZStd::string FindGemAsset(const char* assetRootRelativePath)
    {
        AZ::IO::FileIOBase* fileIO = AZ::IO::FileIOBase::GetInstance();
        if (fileIO == nullptr)
        {
            return {};
        }

        for (const char* root : { "@gemroot:Effekseer@/Assets/", "@engroot@/Gems/Effekseer/Assets/" })
        {
            AZStd::string candidate = AZStd::string(root) + assetRootRelativePath;
            if (fileIO->Exists(candidate.c_str()))
            {
                return candidate;
            }
        }

#if defined(EFFEKSEER_GEM_SOURCE_DIR)
        {
            const AZStd::string candidate =
                AZStd::string(EFFEKSEER_GEM_SOURCE_DIR) + "/Assets/" + assetRootRelativePath;
            if (fileIO->Exists(candidate.c_str()))
            {
                return candidate;
            }
        }
#endif

        const AZStd::string enginePath(AZ::Utils::GetEnginePath().c_str());
        if (!enginePath.empty())
        {
            const AZStd::string candidate = enginePath + "/Gems/Effekseer/Assets/" + assetRootRelativePath;
            if (fileIO->Exists(candidate.c_str()))
            {
                return candidate;
            }
        }

        char executableBuffer[AZ_MAX_PATH_LEN] = { 0 };
        AZ::IO::FixedMaxPath executablePath;
        if (AZ::Utils::GetExecutablePath(executableBuffer, AZ_ARRAY_SIZE(executableBuffer)).m_pathStored ==
            AZ::Utils::ExecutablePathResult::Success)
        {
            executablePath = executableBuffer;
        }

        if (!executablePath.empty())
        {
            AZ::IO::FixedMaxPath directory = executablePath.ParentPath();
            for (int depth = 0; depth < 8 && !directory.empty(); ++depth)
            {
                const AZ::IO::FixedMaxPath candidate =
                    directory / "Gems" / "Effekseer" / "Assets" / assetRootRelativePath;
                if (fileIO->Exists(candidate.c_str()))
                {
                    return candidate.c_str();
                }
                directory = directory.ParentPath();
            }
        }

        return {};
    }

    inline bool ReadFileBytes(const AZStd::string& path, AZStd::vector<AZ::u8>& outBytes)
    {
        AZ::IO::FileIOStream stream(path.c_str(), AZ::IO::OpenMode::ModeRead | AZ::IO::OpenMode::ModeBinary);
        if (!stream.IsOpen())
        {
            return false;
        }

        const AZ::IO::SizeType length = stream.GetLength();
        outBytes.resize(static_cast<size_t>(length));
        if (length > 0 && stream.Read(length, outBytes.data()) != length)
        {
            return false;
        }

        return true;
    }

    inline const char* SampleEffectPath()
    {
        return "Effekseer/Sample/00_Basic/Simple_Ring_Shape1.efkefc";
    }
    struct ScopedGenericClassInfoCleanup final
    {
        ScopedGenericClassInfoCleanup() = default;
        ScopedGenericClassInfoCleanup(const ScopedGenericClassInfoCleanup&) = delete;
        ScopedGenericClassInfoCleanup& operator=(const ScopedGenericClassInfoCleanup&) = delete;
        ~ScopedGenericClassInfoCleanup()
        {
            AZ::GetGlobalSerializeContextModule().Cleanup();
        }
    };
}
