/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <Asset/EffekseerPackageUtils.h>

#include <AzCore/IO/FileIO.h>

#include <zlib.h>

#include <cstring>

namespace EffekseerGem
{
    namespace
    {
        constexpr AZ::u32 EndOfCentralDirectorySignature = 0x06054b50;
        constexpr AZ::u32 CentralDirectorySignature = 0x02014b50;
        constexpr AZ::u32 LocalFileHeaderSignature = 0x04034b50;
        constexpr size_t EndOfCentralDirectorySize = 22;
        constexpr size_t MaximumCommentSize = 0xffff;

        AZ::u16 ZipReadU16(const AZ::u8* data)
        {
            return static_cast<AZ::u16>(data[0] | (data[1] << 8));
        }

        AZ::u32 ZipReadU32(const AZ::u8* data)
        {
            return static_cast<AZ::u32>(data[0]) | (static_cast<AZ::u32>(data[1]) << 8) |
                (static_cast<AZ::u32>(data[2]) << 16) | (static_cast<AZ::u32>(data[3]) << 24);
        }

        bool NormalizeEntryPath(const char* name, size_t nameLength, AZStd::string& outPath)
        {
            outPath.clear();
            if (nameLength == 0)
            {
                return false;
            }

            AZStd::string path(name, nameLength);
            for (char& character : path)
            {
                if (character == '\\')
                {
                    character = '/';
                }
            }

            if (path.front() == '/' || path.find(':') != AZStd::string::npos)
            {
                return false;
            }

            bool hasSegment = false;
            size_t start = 0;
            while (start <= path.size())
            {
                const size_t separator = path.find('/', start);
                const size_t end = separator == AZStd::string::npos ? path.size() : separator;
                const AZStd::string_view segment(path.c_str() + start, end - start);
                if (segment == "..")
                {
                    return false;
                }
                if (!segment.empty())
                {
                    hasSegment = true;
                }
                if (separator == AZStd::string::npos)
                {
                    break;
                }
                start = separator + 1;
            }

            outPath = path;
            return hasSegment;
        }

        bool InflateRaw(const AZ::u8* compressed, size_t compressedSize, size_t uncompressedSize,
            AZStd::vector<AZ::u8>& outBytes)
        {
            outBytes.resize(uncompressedSize);

            z_stream stream{};
            if (inflateInit2(&stream, -MAX_WBITS) != Z_OK)
            {
                return false;
            }

            stream.next_in = const_cast<Bytef*>(reinterpret_cast<const Bytef*>(compressed));
            stream.avail_in = static_cast<uInt>(compressedSize);
            stream.next_out = reinterpret_cast<Bytef*>(outBytes.data());
            stream.avail_out = static_cast<uInt>(uncompressedSize);

            const int result = inflate(&stream, Z_FINISH);
            const bool ok = result == Z_STREAM_END ||
                (result == Z_OK && stream.total_out == uncompressedSize && stream.avail_in == 0);
            inflateEnd(&stream);
            return ok;
        }
    }

    bool LooksLikeZipArchive(const void* data, size_t size)
    {
        if (data == nullptr || size < 4)
        {
            return false;
        }

        const auto* bytes = static_cast<const AZ::u8*>(data);
        return ZipReadU32(bytes) == LocalFileHeaderSignature;
    }

    bool ExtractEfkPackage(
        const void* data, size_t size, AZStd::vector<EfkPackageFile>& outFiles, AZStd::string& outError)
    {
        outFiles.clear();
        outError.clear();

        if (data == nullptr || size < EndOfCentralDirectorySize)
        {
            outError = "the package is empty";
            return false;
        }

        const auto* bytes = static_cast<const AZ::u8*>(data);

        size_t eocdOffset = size;
        const size_t scanStart = size > (EndOfCentralDirectorySize + MaximumCommentSize)
            ? size - (EndOfCentralDirectorySize + MaximumCommentSize)
            : 0;
        for (size_t candidate = size - EndOfCentralDirectorySize;; --candidate)
        {
            if (ZipReadU32(bytes + candidate) == EndOfCentralDirectorySignature)
            {
                eocdOffset = candidate;
                break;
            }
            if (candidate == scanStart)
            {
                break;
            }
        }

        if (eocdOffset == size)
        {
            outError = "the package is not a ZIP archive (no end-of-central-directory record)";
            return false;
        }

        const AZ::u16 diskNumber = ZipReadU16(bytes + eocdOffset + 4);
        const AZ::u16 centralDirectoryDisk = ZipReadU16(bytes + eocdOffset + 6);
        const AZ::u16 entryCount = ZipReadU16(bytes + eocdOffset + 10);
        const AZ::u32 centralDirectorySize = ZipReadU32(bytes + eocdOffset + 12);
        const AZ::u32 centralDirectoryOffset = ZipReadU32(bytes + eocdOffset + 16);

        if (diskNumber != 0 || centralDirectoryDisk != 0)
        {
            outError = "multi-disk ZIP archives are not supported";
            return false;
        }
        if (centralDirectoryOffset == 0xffffffff || centralDirectorySize == 0xffffffff || entryCount == 0xffff)
        {
            outError = "ZIP64 packages are not supported; export the package again without ZIP64";
            return false;
        }
        if (static_cast<size_t>(centralDirectoryOffset) + centralDirectorySize > size)
        {
            outError = "the package's central directory is outside the file";
            return false;
        }

        size_t cursor = centralDirectoryOffset;
        for (AZ::u16 entryIndex = 0; entryIndex < entryCount; ++entryIndex)
        {
            if (cursor + 46 > size || ZipReadU32(bytes + cursor) != CentralDirectorySignature)
            {
                outError = "the package's central directory is corrupt";
                return false;
            }

            const AZ::u16 flags = ZipReadU16(bytes + cursor + 8);
            const AZ::u16 method = ZipReadU16(bytes + cursor + 10);
            const AZ::u32 compressedSize = ZipReadU32(bytes + cursor + 20);
            const AZ::u32 uncompressedSize = ZipReadU32(bytes + cursor + 24);
            const AZ::u16 nameLength = ZipReadU16(bytes + cursor + 28);
            const AZ::u16 extraLength = ZipReadU16(bytes + cursor + 30);
            const AZ::u16 commentLength = ZipReadU16(bytes + cursor + 32);
            const AZ::u32 localHeaderOffset = ZipReadU32(bytes + cursor + 42);

            if (cursor + 46 + nameLength > size)
            {
                outError = "a package entry name runs past the end of the file";
                return false;
            }

            if ((flags & 0x1) != 0)
            {
                outError = "encrypted packages are not supported";
                return false;
            }

            const char* name = reinterpret_cast<const char*>(bytes + cursor + 46);
            cursor += 46 + nameLength + extraLength + commentLength;

            const bool isDirectory = nameLength > 0 && (name[nameLength - 1] == '/' || name[nameLength - 1] == '\\');
            if (isDirectory)
            {
                continue;
            }

            AZStd::string relativePath;
            if (!NormalizeEntryPath(name, nameLength, relativePath))
            {
                outError = AZStd::string::format(
                    "the package contains an unsafe path ('%.*s'); refusing to extract it",
                    static_cast<int>(nameLength), name);
                outFiles.clear();
                return false;
            }

            if (static_cast<size_t>(localHeaderOffset) + 30 > size ||
                ZipReadU32(bytes + localHeaderOffset) != LocalFileHeaderSignature)
            {
                outError = "a package entry has no local header";
                return false;
            }

            const AZ::u16 localNameLength = ZipReadU16(bytes + localHeaderOffset + 26);
            const AZ::u16 localExtraLength = ZipReadU16(bytes + localHeaderOffset + 28);
            const size_t dataOffset = localHeaderOffset + 30 + localNameLength + localExtraLength;
            if (dataOffset + compressedSize > size)
            {
                outError = "a package entry's data runs past the end of the file";
                return false;
            }

            EfkPackageFile file;
            file.m_path = AZStd::move(relativePath);

            if (method == 0)
            {
                if (compressedSize != uncompressedSize)
                {
                    outError = "a stored package entry has mismatched sizes";
                    return false;
                }
                file.m_bytes.assign(bytes + dataOffset, bytes + dataOffset + compressedSize);
            }
            else if (method == 8)
            {
                if (!InflateRaw(bytes + dataOffset, compressedSize, uncompressedSize, file.m_bytes))
                {
                    outError = AZStd::string::format("could not inflate package entry '%s'", file.m_path.c_str());
                    return false;
                }
            }
            else
            {
                outError = AZStd::string::format(
                    "package entry '%s' uses unsupported compression method %u; repack it as a normal ZIP",
                    file.m_path.c_str(), method);
                return false;
            }

            outFiles.push_back(AZStd::move(file));
        }

        if (outFiles.empty())
        {
            outError = "the package contains no files";
            return false;
        }

        return true;
    }

    bool WriteEfkPackageFiles(
        const AZStd::vector<EfkPackageFile>& files,
        const AZStd::string& destinationRoot,
        AZStd::vector<AZStd::string>& outWritten,
        AZStd::string& outError)
    {
        outWritten.clear();
        outError.clear();

        AZ::IO::FileIOBase* fileIO = AZ::IO::FileIOBase::GetInstance();
        if (fileIO == nullptr)
        {
            outError = "no file IO is available";
            return false;
        }
        if (destinationRoot.empty())
        {
            outError = "the destination folder is empty";
            return false;
        }

        for (const EfkPackageFile& file : files)
        {
            AZStd::string fullPath = destinationRoot;
            if (fullPath.back() != '/' && fullPath.back() != '\\')
            {
                fullPath += '/';
            }
            fullPath += file.m_path;

            const size_t lastSeparator = fullPath.find_last_of("/\\");
            if (lastSeparator != AZStd::string::npos)
            {
                fileIO->CreatePath(AZStd::string(fullPath.c_str(), lastSeparator).c_str());
            }

            AZ::IO::FileIOStream stream(
                fullPath.c_str(),
                AZ::IO::OpenMode::ModeWrite | AZ::IO::OpenMode::ModeCreatePath | AZ::IO::OpenMode::ModeBinary);
            if (!stream.IsOpen())
            {
                outError = AZStd::string::format("could not create '%s'", fullPath.c_str());
                return false;
            }

            if (!file.m_bytes.empty() &&
                stream.Write(file.m_bytes.size(), file.m_bytes.data()) != file.m_bytes.size())
            {
                outError = AZStd::string::format("could not write '%s'", fullPath.c_str());
                return false;
            }

            outWritten.push_back(AZStd::move(fullPath));
        }

        return true;
    }
}
