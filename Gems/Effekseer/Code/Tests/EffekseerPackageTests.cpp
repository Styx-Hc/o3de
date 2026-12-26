/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <AzTest/AzTest.h>

#include <Asset/EffekseerPackageUtils.h>

#include <AzCore/std/containers/vector.h>
#include <AzCore/std/string/string.h>

#include <zlib.h>

#include <cstring>

namespace
{
    struct ZipEntry
    {
        AZStd::string m_name;
        AZStd::vector<AZ::u8> m_data;
        bool m_deflate = false;
        bool m_encrypted = false;
    };

    void ZipAppendU16(AZStd::vector<AZ::u8>& bytes, AZ::u16 value)
    {
        bytes.push_back(static_cast<AZ::u8>(value & 0xff));
        bytes.push_back(static_cast<AZ::u8>((value >> 8) & 0xff));
    }

    void ZipAppendU32(AZStd::vector<AZ::u8>& bytes, AZ::u32 value)
    {
        for (int shift = 0; shift < 32; shift += 8)
        {
            bytes.push_back(static_cast<AZ::u8>((value >> shift) & 0xff));
        }
    }

    AZStd::vector<AZ::u8> DeflateRaw(const AZStd::vector<AZ::u8>& input)
    {
        z_stream stream{};
        if (deflateInit2(&stream, Z_DEFAULT_COMPRESSION, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY) != Z_OK)
        {
            return {};
        }

        AZStd::vector<AZ::u8> output(deflateBound(&stream, static_cast<uLong>(input.size())));
        stream.next_in = const_cast<Bytef*>(reinterpret_cast<const Bytef*>(input.data()));
        stream.avail_in = static_cast<uInt>(input.size());
        stream.next_out = reinterpret_cast<Bytef*>(output.data());
        stream.avail_out = static_cast<uInt>(output.size());

        const int result = deflate(&stream, Z_FINISH);
        const size_t produced = stream.total_out;
        deflateEnd(&stream);

        if (result != Z_STREAM_END)
        {
            return {};
        }
        output.resize(produced);
        return output;
    }

    AZStd::vector<AZ::u8> BuildZip(const AZStd::vector<ZipEntry>& entries)
    {
        AZStd::vector<AZ::u8> archive;
        struct CentralEntry
        {
            AZ::u32 m_offset = 0;
            AZ::u32 m_compressedSize = 0;
            AZ::u32 m_uncompressedSize = 0;
            AZ::u16 m_method = 0;
            AZ::u16 m_flags = 0;
            AZStd::string m_name;
        };
        AZStd::vector<CentralEntry> central;

        for (const ZipEntry& entry : entries)
        {
            CentralEntry record;
            record.m_offset = static_cast<AZ::u32>(archive.size());
            record.m_name = entry.m_name;
            record.m_flags = entry.m_encrypted ? 0x1 : 0;
            record.m_method = entry.m_deflate ? 8 : 0;
            record.m_uncompressedSize = static_cast<AZ::u32>(entry.m_data.size());

            const AZStd::vector<AZ::u8> payload = entry.m_deflate ? DeflateRaw(entry.m_data) : entry.m_data;
            record.m_compressedSize = static_cast<AZ::u32>(payload.size());

            ZipAppendU32(archive, 0x04034b50);
            ZipAppendU16(archive, 20);
            ZipAppendU16(archive, record.m_flags);
            ZipAppendU16(archive, record.m_method);
            ZipAppendU16(archive, 0);
            ZipAppendU16(archive, 0);
            ZipAppendU32(archive, 0);
            ZipAppendU32(archive, record.m_compressedSize);
            ZipAppendU32(archive, record.m_uncompressedSize);
            ZipAppendU16(archive, static_cast<AZ::u16>(entry.m_name.size()));
            ZipAppendU16(archive, 0);
            archive.insert(archive.end(), entry.m_name.begin(), entry.m_name.end());
            archive.insert(archive.end(), payload.begin(), payload.end());

            central.push_back(AZStd::move(record));
        }

        const AZ::u32 centralOffset = static_cast<AZ::u32>(archive.size());
        for (const CentralEntry& record : central)
        {
            ZipAppendU32(archive, 0x02014b50);
            ZipAppendU16(archive, 20);
            ZipAppendU16(archive, 20);
            ZipAppendU16(archive, record.m_flags);
            ZipAppendU16(archive, record.m_method);
            ZipAppendU16(archive, 0);
            ZipAppendU16(archive, 0);
            ZipAppendU32(archive, 0);
            ZipAppendU32(archive, record.m_compressedSize);
            ZipAppendU32(archive, record.m_uncompressedSize);
            ZipAppendU16(archive, static_cast<AZ::u16>(record.m_name.size()));
            ZipAppendU16(archive, 0);
            ZipAppendU16(archive, 0);
            ZipAppendU16(archive, 0);
            ZipAppendU16(archive, 0);
            ZipAppendU32(archive, 0);
            ZipAppendU32(archive, record.m_offset);
            archive.insert(archive.end(), record.m_name.begin(), record.m_name.end());
        }
        const AZ::u32 centralSize = static_cast<AZ::u32>(archive.size()) - centralOffset;

        ZipAppendU32(archive, 0x06054b50);
        ZipAppendU16(archive, 0);
        ZipAppendU16(archive, 0);
        ZipAppendU16(archive, static_cast<AZ::u16>(central.size()));
        ZipAppendU16(archive, static_cast<AZ::u16>(central.size()));
        ZipAppendU32(archive, centralSize);
        ZipAppendU32(archive, centralOffset);
        ZipAppendU16(archive, 0);
        return archive;
    }

    AZStd::vector<AZ::u8> ToBytes(const char* text)
    {
        return AZStd::vector<AZ::u8>(text, text + strlen(text));
    }
}

TEST(EffekseerPackage, ExtractsStoredEntries)
{
    ZipEntry texture;
    texture.m_name = "Textures/smoke.png";
    texture.m_data = ToBytes("not really a png");
    ZipEntry project;
    project.m_name = "effect.efkproj";
    project.m_data = ToBytes("<project/>");

    const AZStd::vector<AZ::u8> archive = BuildZip({ texture, project });
    ASSERT_TRUE(EffekseerGem::LooksLikeZipArchive(archive.data(), archive.size()));

    AZStd::vector<EffekseerGem::EfkPackageFile> files;
    AZStd::string error;
    ASSERT_TRUE(EffekseerGem::ExtractEfkPackage(archive.data(), archive.size(), files, error)) << error.c_str();
    ASSERT_EQ(files.size(), 2u);
    EXPECT_EQ(files[0].m_path, "Textures/smoke.png");
    EXPECT_EQ(files[0].m_bytes, ToBytes("not really a png"));
    EXPECT_EQ(files[1].m_path, "effect.efkproj");
}

TEST(EffekseerPackage, ExtractsDeflatedEntries)
{
    AZStd::string largeText;
    for (int index = 0; index < 500; ++index)
    {
        largeText += AZStd::string::format("Effekseer package line %d\n", index);
    }

    ZipEntry entry;
    entry.m_name = "Textures/repeated.txt";
    entry.m_data = AZStd::vector<AZ::u8>(largeText.begin(), largeText.end());
    entry.m_deflate = true;

    const AZStd::vector<AZ::u8> archive = BuildZip({ entry });
    EXPECT_LT(archive.size(), entry.m_data.size());

    AZStd::vector<EffekseerGem::EfkPackageFile> files;
    AZStd::string error;
    ASSERT_TRUE(EffekseerGem::ExtractEfkPackage(archive.data(), archive.size(), files, error)) << error.c_str();
    ASSERT_EQ(files.size(), 1u);
    EXPECT_EQ(files[0].m_path, "Textures/repeated.txt");
    ASSERT_EQ(files[0].m_bytes.size(), entry.m_data.size());
    EXPECT_EQ(memcmp(files[0].m_bytes.data(), entry.m_data.data(), entry.m_data.size()), 0);
}

TEST(EffekseerPackage, RejectsUnsafePaths)
{
    ZipEntry escape;
    escape.m_name = "../outside.txt";
    escape.m_data = ToBytes("x");
    const AZStd::vector<AZ::u8> archive = BuildZip({ escape });

    AZStd::vector<EffekseerGem::EfkPackageFile> files;
    AZStd::string error;
    EXPECT_FALSE(EffekseerGem::ExtractEfkPackage(archive.data(), archive.size(), files, error));
    EXPECT_NE(error.find("unsafe path"), AZStd::string::npos);

    ZipEntry absolute;
    absolute.m_name = "/etc/passwd";
    absolute.m_data = ToBytes("x");
    const AZStd::vector<AZ::u8> absoluteArchive = BuildZip({ absolute });
    error.clear();
    EXPECT_FALSE(EffekseerGem::ExtractEfkPackage(absoluteArchive.data(), absoluteArchive.size(), files, error));
}

TEST(EffekseerPackage, RejectsEncryptedAndInvalidArchives)
{
    ZipEntry encrypted;
    encrypted.m_name = "secret.txt";
    encrypted.m_data = ToBytes("x");
    encrypted.m_encrypted = true;
    const AZStd::vector<AZ::u8> archive = BuildZip({ encrypted });
    AZStd::vector<EffekseerGem::EfkPackageFile> files;
    AZStd::string error;
    EXPECT_FALSE(EffekseerGem::ExtractEfkPackage(archive.data(), archive.size(), files, error));
    EXPECT_NE(error.find("encrypted"), AZStd::string::npos);

    const AZ::u8 garbage[] = { 'N', 'O', 'T', 'A', 'Z', 'I', 'P' };
    error.clear();
    EXPECT_FALSE(EffekseerGem::LooksLikeZipArchive(garbage, sizeof(garbage)));
    EXPECT_FALSE(EffekseerGem::ExtractEfkPackage(garbage, sizeof(garbage), files, error));
    EXPECT_FALSE(error.empty());
}
