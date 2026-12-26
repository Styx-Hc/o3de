/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <Asset/EffekseerDependencyScanner.h>

#include <EffekseerInternal.h>

#include <AzCore/Debug/Trace.h>
#include <AzCore/std/containers/set.h>
#include <AzCore/std/sort.h>

#include <Effekseer.h>
#include <Effekseer/Effekseer.EffectImplemented.h>
#include <Effekseer/IO/Effekseer.EfkEfcFactory.h>

namespace EffekseerGem
{
    namespace
    {
        class PlaceholderTexture final : public Effekseer::Backend::Texture
        {
        public:
            PlaceholderTexture()
            {
                param_.Format = Effekseer::Backend::TextureFormatType::R8G8B8A8_UNORM;
                param_.Size = { 1, 1, 1 };
                param_.MipLevelCount = 1;
            }
        };

        class RecordingTextureLoader final : public Effekseer::TextureLoader
        {
        public:
            RecordingTextureLoader(AZStd::vector<EffekseerEffectAsset::Dependency>& dependencies)
                : m_dependencies(dependencies)
            {
            }

            using Effekseer::TextureLoader::Load;

            Effekseer::TextureRef Load(const char16_t* path, Effekseer::TextureType textureType) override
            {
                const char* kind = "texture";
                if (textureType == Effekseer::TextureType::Normal)
                {
                    kind = "normal";
                }
                else if (textureType == Effekseer::TextureType::Distortion)
                {
                    kind = "distortion";
                }

                Record(FromUtf16(path), kind);

                Effekseer::TextureRef texture = Effekseer::TextureRef(new Effekseer::Texture());
                texture->SetBackend(Effekseer::Backend::TextureRef(new PlaceholderTexture()));
                return texture;
            }

            void Unload(Effekseer::TextureRef) override
            {
            }

            void Record(AZStd::string&& reference, const char* kind)
            {
                if (!reference.empty())
                {
                    m_dependencies.push_back({ AZStd::move(reference), {}, kind });
                }
            }

        private:
            AZStd::vector<EffekseerEffectAsset::Dependency>& m_dependencies;
        };

        class RecordingModelLoader final : public Effekseer::ModelLoader
        {
        public:
            RecordingModelLoader(AZStd::function<void(AZStd::string&&, const char*)> record)
                : m_record(AZStd::move(record))
            {
            }

            using Effekseer::ModelLoader::Load;

            Effekseer::ModelRef Load(const char16_t* path) override
            {
                m_record(FromUtf16(path), "model");
                return nullptr;
            }

        private:
            AZStd::function<void(AZStd::string&&, const char*)> m_record;
        };

        class RecordingMaterialLoader final : public Effekseer::MaterialLoader
        {
        public:
            RecordingMaterialLoader(AZStd::function<void(AZStd::string&&, const char*)> record)
                : m_record(AZStd::move(record))
            {
            }

            using Effekseer::MaterialLoader::Load;

            Effekseer::MaterialRef Load(const char16_t* path) override
            {
                m_record(FromUtf16(path), "material");
                return nullptr;
            }

        private:
            AZStd::function<void(AZStd::string&&, const char*)> m_record;
        };

        class RecordingSoundLoader final : public Effekseer::SoundLoader
        {
        public:
            RecordingSoundLoader(AZStd::function<void(AZStd::string&&, const char*)> record)
                : m_record(AZStd::move(record))
            {
            }

            using Effekseer::SoundLoader::Load;

            Effekseer::SoundDataRef Load(const char16_t* path) override
            {
                m_record(FromUtf16(path), "sound");
                return nullptr;
            }

        private:
            AZStd::function<void(AZStd::string&&, const char*)> m_record;
        };

        class RecordingCurveLoader final : public Effekseer::CurveLoader
        {
        public:
            RecordingCurveLoader(AZStd::function<void(AZStd::string&&, const char*)> record)
                : m_record(AZStd::move(record))
            {
            }

            using Effekseer::CurveLoader::Load;

            Effekseer::CurveRef Load(const char16_t* path) override
            {
                m_record(FromUtf16(path), "curve");
                return nullptr;
            }

        private:
            AZStd::function<void(AZStd::string&&, const char*)> m_record;
        };

        void NormalizeDependencies(const AZStd::vector<EffekseerEffectAsset::Dependency>& recorded,
            AZStd::vector<EffekseerEffectAsset::Dependency>& outDependencies)
        {
            AZStd::set<AZStd::string> seen;
            outDependencies.clear();

            for (const EffekseerEffectAsset::Dependency& dependency : recorded)
            {
                AZStd::string key = dependency.m_kind;
                key += '|';
                key += dependency.m_reference;
                if (seen.insert(key).second)
                {
                    outDependencies.push_back(dependency);
                }
            }

            AZStd::sort(outDependencies.begin(), outDependencies.end(),
                [](const EffekseerEffectAsset::Dependency& a, const EffekseerEffectAsset::Dependency& b)
                {
                    if (a.m_kind != b.m_kind)
                    {
                        return a.m_kind < b.m_kind;
                    }
                    return a.m_reference < b.m_reference;
                });
        }
    }

    bool EffekseerDependencyScanner::Scan(
        const void* effectData,
        size_t effectDataSize,
        AZStd::vector<EffekseerEffectAsset::Dependency>& outDependencies,
        AZStd::string& outError)
    {
        outDependencies.clear();
        outError.clear();

        if (effectData == nullptr || effectDataSize == 0)
        {
            outError = "the effect data is empty";
            return false;
        }

        Effekseer::SettingRef setting = Effekseer::Setting::Create();
        if (!setting)
        {
            outError = "Effekseer::Setting::Create failed";
            return false;
        }

        setting->SetCoordinateSystem(Effekseer::CoordinateSystem::RH);

        AZStd::vector<EffekseerEffectAsset::Dependency> recorded;

        auto record = [&recorded](AZStd::string&& reference, const char* kind)
        {
            if (!reference.empty())
            {
                recorded.push_back({ AZStd::move(reference), {}, kind });
            }
        };

        Effekseer::TextureLoaderRef textureLoader = Effekseer::MakeRefPtr<RecordingTextureLoader>(recorded);
        setting->SetTextureLoader(textureLoader);
        setting->SetModelLoader(Effekseer::MakeRefPtr<RecordingModelLoader>(record));
        setting->SetMaterialLoader(Effekseer::MakeRefPtr<RecordingMaterialLoader>(record));
        setting->SetSoundLoader(Effekseer::MakeRefPtr<RecordingSoundLoader>(record));
        setting->SetCurveLoader(Effekseer::MakeRefPtr<RecordingCurveLoader>(record));

        const auto* bytes = static_cast<const AZ::u8*>(effectData);
        if (effectDataSize >= 4 && bytes[0] == 'P' && bytes[1] == 'K')
        {
            outError = "the file is an .efkpkg package (a zipped designer project); export a compiled "
                       ".efkefc or .efk binary from the Effekseer designer instead";
            return false;
        }

        Effekseer::EfkEfcFile container(effectData, static_cast<int32_t>(effectDataSize));
        if (container.IsValid() && container.ReadRuntimeData().data == nullptr)
        {
            outError = "the .efkefc container has no runtime BIN_ chunk (the file may be truncated - "
                       "e.g. still being copied - or saved without compiled effect data)";
            return false;
        }

        auto padded = MakePaddedEffectData(effectData, effectDataSize);
        Effekseer::EffectRef effect = Effekseer::Effect::Create(setting, padded.data(), static_cast<int32_t>(effectDataSize));
        if (!effect)
        {
            outError = "Effekseer::Effect::Create rejected the buffer (not a compiled .efkefc, or a newer format)";
            return false;
        }

        const int64_t overrun = static_cast<const Effekseer::EffectImplemented*>(effect.Get())->GetLoadDataOverrun();
        if (overrun > static_cast<int64_t>(EffectDataPaddingBytes))
        {
            outError = AZStd::string::format(
                "the effect's node data overran the file by %lld bytes (the file is malformed or "
                "written by an incompatible Effekseer version)", overrun);
            return false;
        }
        if (overrun > 0)
        {
            AZ_Warning(LogWindow, false,
                "Effekseer: the effect's node data ends %lld bytes earlier than its declared format "
                "version requires (an alpha-era Effekseer designer file). Missing fields default to "
                "zero; re-exporting the effect from the current designer produces a clean file.",
                overrun);
        }

        auto recordAll = [&record](int32_t count, auto getPath, const char* kind)
        {
            for (int32_t i = 0; i < count; ++i)
            {
                record(FromUtf16(getPath(i)), kind);
            }
        };

        recordAll(effect->GetColorImageCount(), [&effect](int32_t i) { return effect->GetColorImagePath(i); }, "texture");
        recordAll(effect->GetNormalImageCount(), [&effect](int32_t i) { return effect->GetNormalImagePath(i); }, "normal");
        recordAll(effect->GetDistortionImageCount(), [&effect](int32_t i) { return effect->GetDistortionImagePath(i); }, "distortion");
        recordAll(effect->GetModelCount(), [&effect](int32_t i) { return effect->GetModelPath(i); }, "model");
        recordAll(effect->GetMaterialCount(), [&effect](int32_t i) { return effect->GetMaterialPath(i); }, "material");
        recordAll(effect->GetWaveCount(), [&effect](int32_t i) { return effect->GetWavePath(i); }, "sound");
        recordAll(effect->GetCurveCount(), [&effect](int32_t i) { return effect->GetCurvePath(i); }, "curve");

        NormalizeDependencies(recorded, outDependencies);

        effect.Reset();
        setting.Reset();

        return true;
    }
}
