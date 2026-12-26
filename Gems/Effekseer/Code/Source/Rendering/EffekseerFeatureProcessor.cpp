/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <Rendering/EffekseerFeatureProcessor.h>

#include <EffekseerInternal.h>

#include <Rendering/EffekseerAtomRenderer.h>
#include <Rendering/EffekseerDepthReconstruction.h>
#include <Rendering/EffekseerGpuParticles.h>
#include <Rendering/EffekseerRasterPass.h>
#include <Asset/EffekseerEffectReport.h>
#include <Runtime/EffekseerAtomCurveLoader.h>
#include <Runtime/EffekseerAtomMaterialLoader.h>
#include <Runtime/EffekseerAtomModelLoader.h>
#include <Runtime/EffekseerAtomSoundLoader.h>
#include <Runtime/EffekseerMiniAudioSoundPlayer.h>
#include <Runtime/EffekseerAtomTextureLoader.h>
#include <Runtime/EffekseerPlaybackTime.h>
#include <Runtime/EffekseerSceneLighting.h>
#include <Runtime/EffekseerTransformUtils.h>

#include <Atom/RPI.Reflect/Asset/AssetUtils.h>
#include <Atom/RPI.Public/DynamicDraw/DynamicDrawInterface.h>
#include <Atom/RPI.Public/Image/AttachmentImage.h>
#include <Atom/RPI.Public/Pass/PassAttachment.h>
#include <Atom/RPI.Public/Pass/PassSystemInterface.h>
#include <Atom/RPI.Public/Pass/RasterPass.h>
#include <Atom/RPI.Public/RenderPipeline.h>
#include <Atom/RPI.Public/RPIUtils.h>
#include <Atom/RPI.Public/Scene.h>
#include <Atom/RPI.Public/View.h>
#include <Atom/RPI.Reflect/System/AnyAsset.h>
#include <Atom/RPI.Reflect/Pass/PassRequest.h>
#include <Atom/RPI.Reflect/Shader/ShaderAsset.h>

#include <AzCore/Asset/AssetManagerBus.h>
#include <AzCore/Debug/Trace.h>
#include <AzCore/Math/Uuid.h>
#include <AzCore/Serialization/SerializeContext.h>
#include <AzCore/Settings/SettingsRegistry.h>
#include <AzCore/Math/MathUtils.h>

#include <string>

#include <EffekseerRendererCommon/EffekseerRenderer.Renderer.h>

#include <Effekseer/Effekseer.EffectImplemented.h>
#include <Effekseer/Effekseer.EffectNode.h>
#include <Effekseer/Effekseer.ManagerImplemented.h>

namespace EffekseerGem
{
    namespace
    {
        constexpr int32_t RendererSquareMaxCount = 8000;

        bool SameLightState(const EffekseerLightState& a, const EffekseerLightState& b)
        {
            return a.m_hasLight == b.m_hasLight && a.m_direction == b.m_direction && a.m_color == b.m_color;
        }

        std::u16string ToLiveLinkKey(const AZStd::string& text)
        {
            std::u16string key;
            key.reserve(text.size());
            for (const char character : text)
            {
                key.push_back(static_cast<char16_t>(static_cast<unsigned char>(character)));
            }
            return key;
        }

        bool IsNodeRenderable(const Effekseer::EffectNodeImplemented* node)
        {
            if (!node->IsRendered)
            {
                return false;
            }

            switch (node->GetType())
            {
            case Effekseer::EffectNodeType::Sprite:
            case Effekseer::EffectNodeType::Ribbon:
            case Effekseer::EffectNodeType::Ring:
            case Effekseer::EffectNodeType::Track:
            case Effekseer::EffectNodeType::Model:
                break;
            default:
                return false;
            }

            switch (node->RendererCommon.BasicParameter.MaterialType)
            {
            case Effekseer::RendererMaterialType::Default:
            case Effekseer::RendererMaterialType::Lighting:
            case Effekseer::RendererMaterialType::File:
                return true;
            case Effekseer::RendererMaterialType::BackDistortion:
                return true;
            default:
                return false;
            }
        }

        bool EffectHasRenderableNode(Effekseer::Effect& effect)
        {
            auto* root = static_cast<Effekseer::EffectNodeImplemented*>(effect.GetRoot());
            if (root == nullptr)
            {
                return false;
            }

            bool found = false;
            root->Traverse([&found](Effekseer::EffectNodeImplemented* node)
                {
                    if (IsNodeRenderable(node))
                    {
                        found = true;
                        return false;
                    }
                    return true;
                });
            return found;
        }

        bool EffectHasDistortionNode(Effekseer::Effect& effect)
        {
            auto* root = static_cast<Effekseer::EffectNodeImplemented*>(effect.GetRoot());
            if (root == nullptr)
            {
                return false;
            }

            bool found = false;
            root->Traverse([&found, &effect](Effekseer::EffectNodeImplemented* node)
                {
                    if (node == nullptr || !node->IsRendered)
                    {
                        return true;
                    }
                    const Effekseer::NodeRendererBasicParameter& basic = node->RendererCommon.BasicParameter;
                    bool samplesBackground = basic.MaterialType == Effekseer::RendererMaterialType::BackDistortion;
                    if (!samplesBackground && basic.MaterialType == Effekseer::RendererMaterialType::File &&
                        basic.MaterialRenderDataPtr != nullptr && basic.MaterialRenderDataPtr->MaterialIndex >= 0)
                    {
                        const Effekseer::MaterialRef material = effect.GetMaterial(basic.MaterialRenderDataPtr->MaterialIndex);
                        samplesBackground = material != nullptr && material->IsRefractionRequired;
                    }
                    if (samplesBackground)
                    {
                        found = true;
                        return false;
                    }
                    return true;
                });
            return found;
        }

        void EnsureModelUploaded(Effekseer::Model* model, Effekseer::Backend::GraphicsDevice* graphicsDevice)
        {
            if (model == nullptr || graphicsDevice == nullptr)
            {
                return;
            }

            if (!model->GetIsBufferStoredOnGPU() && !model->StoreBufferToGPU(graphicsDevice, false))
            {
                AZ_WarningOnce(LogWindow, false,
                    "Effekseer could not allocate GPU buffers for a model (%d frame(s)). It will not be drawn, "
                    "but model-based spawning can still sample it.", model->GetFrameCount());
            }

            if (!model->GetIsWireIndexBufferGenerated() && !model->GenerateWireIndexBuffer(graphicsDevice))
            {
                AZ_WarningOnce(LogWindow, false,
                    "Effekseer could not build a model's wireframe index buffer; the wireframe view will "
                    "draw nothing for it.");
            }
        }

    }

    void EffekseerFeatureProcessor::Reflect(AZ::ReflectContext* context)
    {
        if (AZ::SerializeContext* serializeContext = azrtti_cast<AZ::SerializeContext*>(context))
        {
            serializeContext->Class<EffekseerFeatureProcessor, AZ::RPI::FeatureProcessor>()->Version(1);
        }
    }

    EffekseerFeatureProcessor::EffekseerFeatureProcessor()
    {
        do
        {
            m_nextHandle = static_cast<EffectHandle>(AZ::Uuid::CreateRandom().GetHash());
        } while (m_nextHandle == InvalidEffectHandle);
    }

    EffekseerFeatureProcessor::~EffekseerFeatureProcessor() = default;

    void EffekseerFeatureProcessor::Activate()
    {
        if (!InitializeRuntime())
        {
            return;
        }

        if (AZ::RPI::Scene* scene = GetParentScene())
        {
            AZ::RPI::SceneNotificationBus::Handler::BusConnect(scene->GetId());

            for (const AZ::RPI::RenderPipelinePtr& pipeline : scene->GetRenderPipelines())
            {
                AddRenderPasses(pipeline.get());
                pipeline->ProcessQueuedPassChanges();
            }
        }

        AZ::TickBus::Handler::BusConnect();
        m_tickConnected = true;
    }

    void EffekseerFeatureProcessor::Deactivate()
    {
        if (m_tickConnected)
        {
            AZ::TickBus::Handler::BusDisconnect();
            m_tickConnected = false;
        }

        AZ::RPI::SceneNotificationBus::Handler::BusDisconnect();
        ShutdownRuntime();
    }

    bool EffekseerFeatureProcessor::InitializeRuntime()
    {
        if (m_runtimeInitialized)
        {
            return true;
        }

        m_rendererRef = Rendering::AtomRenderer::Create(RendererSquareMaxCount);
        if (m_rendererRef == nullptr)
        {
            AZ_Error(LogWindow, false,
                "Failed to create the Effekseer Atom renderer. Effects in this scene will not render.");
            return false;
        }
        m_renderer = static_cast<Rendering::AtomRenderer*>(m_rendererRef.Get());

        m_manager = Effekseer::Manager::Create(MaxInstances);
        if (m_manager == nullptr)
        {
            AZ_Error(LogWindow, false, "Effekseer::Manager::Create(%d) failed.", MaxInstances);
            m_rendererRef = nullptr;
            m_renderer = nullptr;
            return false;
        }

        m_manager->SetCoordinateSystem(Effekseer::CoordinateSystem::RH);

        m_manager->SetCollisionCallback(
            [this](const Effekseer::Vector3D& start, const Effekseer::Vector3D& end,
                Effekseer::Vector3D& collisionPosition, Effekseer::Vector3D& collisionNormal)
            {
                const Effekseer::Handle updating =
                    static_cast<Effekseer::ManagerImplemented*>(m_manager.Get())->GetCurrentUpdatingHandle();
                if (!ShouldQueryCollisionForHandle(updating, m_collisionGate))
                {
                    return false;
                }

                AZ::Vector3 position = AZ::Vector3::CreateZero();
                AZ::Vector3 normal = AZ::Vector3::CreateAxisZ();
                if (!EffekseerCollision::Query(
                        AZ::Vector3(start.X, start.Y, start.Z), AZ::Vector3(end.X, end.Y, end.Z), position, normal))
                {
                    return false;
                }

                collisionPosition = Effekseer::Vector3D(position.GetX(), position.GetY(), position.GetZ());
                collisionNormal = Effekseer::Vector3D(normal.GetX(), normal.GetY(), normal.GetZ());
                return true;
            });
        m_manager->SetCoordinateSystemMode(Effekseer::CoordinateSystemMode::ExternalConversion);
        if (!m_manager->SetCoordinateSystemTransform(CreateO3DECoordinateSystemTransform()))
        {
            AZ_Error(LogWindow, false, "Failed to configure the Effekseer Y-up to O3DE Z-up coordinate transform.");
            return false;
        }

        m_textureLoader = Effekseer::TextureLoaderRef(aznew AtomTextureLoader());
        m_atomTextureLoader = static_cast<AtomTextureLoader*>(m_textureLoader.Get());
        m_manager->SetTextureLoader(m_textureLoader);

        m_manager->SetSpriteRenderer(m_renderer->CreateSpriteRenderer());
        m_manager->SetRibbonRenderer(m_renderer->CreateRibbonRenderer());
        m_manager->SetRingRenderer(m_renderer->CreateRingRenderer());
        m_manager->SetTrackRenderer(m_renderer->CreateTrackRenderer());
        m_manager->SetModelRenderer(m_renderer->CreateModelRenderer());

        m_modelLoader = Effekseer::ModelLoaderRef(aznew AtomModelLoader(m_renderer->GetGraphicsDevice()));
        m_atomModelLoader = static_cast<AtomModelLoader*>(m_modelLoader.Get());
        m_manager->SetModelLoader(m_modelLoader);

        m_curveLoader = Effekseer::CurveLoaderRef(aznew AtomCurveLoader());
        m_atomCurveLoader = static_cast<AtomCurveLoader*>(m_curveLoader.Get());
        m_manager->SetCurveLoader(m_curveLoader);

        m_materialLoader = Effekseer::MaterialLoaderRef(aznew AtomMaterialLoader());
        m_atomMaterialLoader = static_cast<AtomMaterialLoader*>(m_materialLoader.Get());
        m_manager->SetMaterialLoader(m_materialLoader);

        m_soundLoader = Effekseer::SoundLoaderRef(aznew AtomSoundLoader());
        m_atomSoundLoader = static_cast<AtomSoundLoader*>(m_soundLoader.Get());
        if (m_manager->GetSetting() != nullptr)
        {
            m_manager->GetSetting()->SetSoundLoader(m_soundLoader);
        }
        m_soundPlayer = Effekseer::SoundPlayerRef(aznew MiniAudioSoundPlayer());
        m_manager->SetSoundPlayer(m_soundPlayer);

        AZ::s64 liveLinkPortValue = 0;
        if (AZ::SettingsRegistryInterface* settings = AZ::SettingsRegistry::Get())
        {
            settings->Get(liveLinkPortValue, "/O3DE/Gems/Effekseer/LiveLinkPort");
        }
        const int32_t liveLinkPort = static_cast<int32_t>(liveLinkPortValue);
        if (liveLinkPort > 0 && liveLinkPort <= 65535)
        {
            m_liveLinkServer = Effekseer::Server::Create();
            if (m_liveLinkServer != nullptr &&
                m_liveLinkServer->Start(static_cast<uint16_t>(liveLinkPort)))
            {
                AZ_Printf("Effekseer", "Effekseer live link: listening on port %d for the designer.\n",
                    liveLinkPort);
            }
            else
            {
                AZ_Warning("Effekseer", false,
                    "Effekseer live link: could not listen on port %d; live editing is unavailable.",
                    liveLinkPort);
                m_liveLinkServer = nullptr;
            }
        }

        m_renderer->SetMaterialContextProvider(
            [this](const AZ::Data::Instance<AZ::RPI::Shader>& shader)
            {
                return GetOrCreateMaterialDrawContext(shader);
            });

        if (Rendering::GpuParticleBackend* gpuParticles = m_renderer->GetGpuParticles())
        {
            gpuParticles->InstallFactory(m_manager.Get(), m_renderer->GetGraphicsDevice(), m_renderer);
        }

        m_runtimeInitialized = true;
        return true;
    }

    void EffekseerFeatureProcessor::ShutdownRuntime()
    {
        m_passEntries.clear();

        if (m_renderer != nullptr)
        {
            if (Rendering::GpuParticleBackend* gpuParticles = m_renderer->GetGpuParticles())
            {
                gpuParticles->Shutdown();
            }
        }

        if (m_manager)
        {
            m_manager->StopAllEffects();
            m_manager->SetSpriteRenderer(nullptr);
            m_manager->SetRibbonRenderer(nullptr);
            m_manager->SetRingRenderer(nullptr);
            m_manager->SetTrackRenderer(nullptr);
            m_manager->SetModelRenderer(nullptr);
            m_manager->SetModelLoader(nullptr);
            m_manager->SetCurveLoader(nullptr);
            m_manager->SetMaterialLoader(nullptr);
            m_manager->SetSoundPlayer(nullptr);
            if (m_manager->GetSetting() != nullptr)
            {
                m_manager->GetSetting()->SetSoundLoader(nullptr);
            }
            m_manager->SetTextureLoader(nullptr);
            m_manager->SetCollisionCallback(nullptr);
        }

        if (m_liveLinkServer != nullptr)
        {
            m_liveLinkServer->Stop();
            m_liveLinkServer = nullptr;
        }

        m_instances.clear();
        m_effectCache.clear();
        m_externalModelCache.clear();
        m_manager = nullptr;

        m_renderer = nullptr;
        m_rendererRef = nullptr;
        m_atomTextureLoader = nullptr;
        m_textureLoader = nullptr;
        m_atomModelLoader = nullptr;
        m_modelLoader = nullptr;
        m_atomCurveLoader = nullptr;
        m_curveLoader = nullptr;
        if (m_atomMaterialLoader != nullptr)
        {
            m_atomMaterialLoader->ClearCache();
        }
        m_atomMaterialLoader = nullptr;
        m_materialLoader = nullptr;
        m_atomSoundLoader = nullptr;
        m_soundLoader = nullptr;
        m_soundPlayer = nullptr;
        AZ::Data::AssetBus::MultiHandler::BusDisconnect();
        m_particleShaderSlot = ShaderSlot{ ShaderPath };
        m_modelShaderSlot = ShaderSlot{ ModelShaderPath };

        m_runtimeInitialized = false;
    }

    void EffekseerFeatureProcessor::AddRenderPasses(AZ::RPI::RenderPipeline* pipeline)
    {
        if (pipeline == nullptr)
        {
            return;
        }

        const AZ::Name anchorName(AnchorPassName);
        if (pipeline->FindFirstPass(anchorName) == nullptr)
        {
            return;
        }

        const bool hasMainPass = pipeline->FindFirstPass(AZ::Name(PassName)) != nullptr;
        const bool hasPrepass = pipeline->FindFirstPass(AZ::Name(PrepassName)) != nullptr;
        if (hasMainPass && hasPrepass)
        {
            TrackPass(pipeline);
            return;
        }
        if (hasMainPass || hasPrepass)
        {
            AZ_WarningOnce(LogWindow, false,
                "Render pipeline '%s' contains only one half of the Effekseer pass pair; refraction "
                "background capture may be incomplete until the pipeline is rebuilt.",
                pipeline->GetId().GetCStr());
            TrackPass(pipeline);
            return;
        }

        const auto createPassFromRequest = [](const char* requestPath, const char* passName) -> AZ::RPI::Ptr<AZ::RPI::Pass>
        {
            AZ::Data::Asset<AZ::RPI::AnyAsset> requestAsset = AZ::RPI::AssetUtils::LoadAssetByProductPath<AZ::RPI::AnyAsset>(
                requestPath, AZ::RPI::AssetUtils::TraceLevel::Warning);
            if (!requestAsset.IsReady())
            {
                AZ_Error(LogWindow, false,
                    "Could not load the Effekseer pass request '%s'. Effects will not render until it cooks.",
                    requestPath);
                return nullptr;
            }
            const AZ::RPI::PassRequest* request = requestAsset->GetDataAs<AZ::RPI::PassRequest>();
            if (request == nullptr)
            {
                AZ_Error(LogWindow, false, "'%s' does not contain a PassRequest.", requestPath);
                return nullptr;
            }
            AZ::RPI::Ptr<AZ::RPI::Pass> pass = AZ::RPI::PassSystemInterface::Get()->CreatePassFromRequest(request);
            if (pass == nullptr)
            {
                AZ_Error(LogWindow, false, "Failed to create the Effekseer pass '%s' from '%s'.", passName, requestPath);
            }
            return pass;
        };

        AZ::RPI::Ptr<AZ::RPI::Pass> prepass = createPassFromRequest(PrepassRequestPath, PrepassName);
        AZ::RPI::Ptr<AZ::RPI::Pass> mainPass = createPassFromRequest(PassRequestPath, PassName);
        if (prepass == nullptr || mainPass == nullptr)
        {
            return;
        }

        if (!pipeline->AddPassAfter(prepass, anchorName))
        {
            AZ_Error(LogWindow, false,
                "Failed to insert the Effekseer prepass into render pipeline '%s' after '%s'.",
                pipeline->GetId().GetCStr(), AnchorPassName);
            return;
        }
        if (!pipeline->AddPassAfter(mainPass, AZ::Name(PrepassName)))
        {
            AZ_Error(LogWindow, false,
                "Failed to insert the Effekseer pass into render pipeline '%s' after '%s'.",
                pipeline->GetId().GetCStr(), PrepassName);
            return;
        }

        AZ::Data::Asset<AZ::RPI::AnyAsset> copyRequestAsset = AZ::RPI::AssetUtils::LoadAssetByProductPath<AZ::RPI::AnyAsset>(
            BackgroundCopyPassRequestPath, AZ::RPI::AssetUtils::TraceLevel::Warning);
        const AZ::RPI::PassRequest* copyRequest =
            copyRequestAsset.IsReady() ? copyRequestAsset->GetDataAs<AZ::RPI::PassRequest>() : nullptr;
        AZ::RPI::Ptr<AZ::RPI::Pass> copyPass =
            copyRequest != nullptr ? AZ::RPI::PassSystemInterface::Get()->CreatePassFromRequest(copyRequest) : nullptr;
        if (copyPass != nullptr && !pipeline->AddPassAfter(copyPass, AZ::Name(PassName)))
        {
            AZ_Error(LogWindow, false,
                "Failed to insert the Effekseer background copy pass into render pipeline '%s' after '%s'. "
                "Refraction materials will draw without the background distortion.",
                pipeline->GetId().GetCStr(), PassName);
        }

        TrackPass(pipeline);
    }

    void EffekseerFeatureProcessor::TrackPass(AZ::RPI::RenderPipeline* pipeline)
    {
        bool hasMain = false;
        bool hasPrepass = false;
        for (PassEntry& entry : m_passEntries)
        {
            if (entry.m_pipeline == pipeline)
            {
                hasMain |= !entry.m_isPrepass;
                hasPrepass |= entry.m_isPrepass;
            }
        }
        if (hasMain && hasPrepass)
        {
            return;
        }

        AZ::RPI::Ptr<AZ::RPI::Pass> mainPass = pipeline->FindFirstPass(AZ::Name(PassName));
        AZ::RPI::Ptr<AZ::RPI::Pass> prepass = pipeline->FindFirstPass(AZ::Name(PrepassName));
        if (mainPass == nullptr || prepass == nullptr)
        {
            return;
        }

        auto mainRaster = azrtti_cast<AZ::RPI::RasterPass*>(mainPass.get());
        auto prepassRaster = azrtti_cast<AZ::RPI::RasterPass*>(prepass.get());
        if (mainRaster == nullptr || prepassRaster == nullptr)
        {
            AZ_Error(LogWindow, false, "An Effekseer pass in pipeline '%s' is not a RasterPass.",
                pipeline->GetId().GetCStr());
            return;
        }

        if (!hasMain)
        {
            PassEntry entry;
            entry.m_pipeline = pipeline;
            entry.m_passName = PassName;
            entry.m_isPrepass = false;
            entry.m_pass = mainRaster;
            entry.m_copyPass = pipeline->FindFirstPass(AZ::Name(BackgroundCopyPassName));
            m_passEntries.push_back(AZStd::move(entry));
        }

        if (!hasPrepass)
        {
            PassEntry entry;
            entry.m_pipeline = pipeline;
            entry.m_passName = PrepassName;
            entry.m_isPrepass = true;
            entry.m_pass = prepassRaster;

            if (m_renderer != nullptr)
            {
                if (Rendering::GpuParticleBackend* gpuParticles = m_renderer->GetGpuParticles())
                {
                    AZ::RPI::Ptr<AZ::RPI::Pass> computePass = pipeline->FindFirstPass(AZ::Name(GpuComputePassName));
                    if (computePass == nullptr)
                    {
                        AZ::RPI::PassDescriptor descriptor{ AZ::Name(GpuComputePassName) };
                        auto gpuPass = Rendering::EffekseerGpuComputePass::Create(descriptor);
                        gpuPass->SetBackend(gpuParticles);
                        gpuPass->SetExecuteBeforePass(prepassRaster);
                        if (pipeline->AddPassAfter(gpuPass, AZ::Name(BackgroundCopyPassName)) ||
                            pipeline->AddPassAfter(gpuPass, AZ::Name(AnchorPassName)))
                        {
                            computePass = AZStd::move(gpuPass);
                        }
                        else
                        {
                            AZ_Warning(LogWindow, false,
                                "Failed to insert the Effekseer GPU particle compute pass into render pipeline '%s'. "
                                "GPU particles will not render.",
                                pipeline->GetId().GetCStr());
                        }
                    }
                    else if (auto* existing = azrtti_cast<Rendering::EffekseerGpuComputePass*>(computePass.get()))
                    {
                        existing->SetBackend(gpuParticles);
                        existing->SetExecuteBeforePass(prepassRaster);
                    }
                    entry.m_gpuComputePass = computePass;
                }
            }

            m_passEntries.push_back(AZStd::move(entry));
        }
    }

    void EffekseerFeatureProcessor::OnRenderPipelineRemoved(AZ::RPI::RenderPipeline* pipeline)
    {
        m_passEntries.erase(
            AZStd::remove_if(m_passEntries.begin(), m_passEntries.end(),
                [pipeline](const PassEntry& entry)
                {
                    return entry.m_pipeline == pipeline;
                }),
            m_passEntries.end());
    }

    bool EffekseerFeatureProcessor::EnsureShader()
    {
        if (m_particleShaderSlot.m_shader.get() != nullptr)
        {
            return true;
        }
        RequestShaderAsset(m_particleShaderSlot);
        return m_particleShaderSlot.m_shader.get() != nullptr;
    }

    bool EffekseerFeatureProcessor::EnsureModelShader()
    {
        if (m_modelShaderSlot.m_shader.get() != nullptr)
        {
            return true;
        }
        RequestShaderAsset(m_modelShaderSlot);
        return m_modelShaderSlot.m_shader.get() != nullptr;
    }

    void EffekseerFeatureProcessor::RequestShaderAsset(ShaderSlot& slot)
    {
        if (slot.m_state != ShaderAssetState::Unrequested)
        {
            return;
        }

        AZ::Data::AssetId assetId;
        AZ::Data::AssetCatalogRequestBus::BroadcastResult(
            assetId,
            &AZ::Data::AssetCatalogRequests::GetAssetIdByPath,
            slot.m_productPath.data(),
            AZ::RPI::ShaderAsset::TYPEINFO_Uuid(),
            false);
        if (!assetId.IsValid())
        {
            slot.m_state = NextShaderAssetState(slot.m_state, ShaderAssetEvent::ResolveFailed);
            AZ_Warning(LogWindow, false,
                "The Effekseer shader product '%s' is not in the asset catalog. Effects wait for it to be "
                "cooked; the next play retries.",
                slot.m_productPath.data());
            return;
        }

        slot.m_asset.Create(assetId, AZ::Data::AssetLoadBehavior::PreLoad, true);
        slot.m_state = NextShaderAssetState(slot.m_state, ShaderAssetEvent::ResolveSucceeded);

        AZ::Data::AssetBus::MultiHandler::BusConnect(assetId);
    }

    EffekseerFeatureProcessor::ShaderSlot* EffekseerFeatureProcessor::FindSlotForAssetId(const AZ::Data::AssetId& assetId)
    {
        if (!assetId.IsValid())
        {
            return nullptr;
        }
        if (assetId == m_particleShaderSlot.m_asset.GetId())
        {
            return &m_particleShaderSlot;
        }
        if (assetId == m_modelShaderSlot.m_asset.GetId())
        {
            return &m_modelShaderSlot;
        }
        return nullptr;
    }

    void EffekseerFeatureProcessor::OnAssetReady(AZ::Data::Asset<AZ::Data::AssetData> asset)
    {
        ShaderSlot* slot = FindSlotForAssetId(asset.GetId());
        if (slot == nullptr)
        {
            return;
        }

        AZ::Data::Instance<AZ::RPI::Shader> shader =
            AZ::RPI::Shader::FindOrCreate(AZ::Data::Asset<AZ::RPI::ShaderAsset>(asset));
        AZ::Data::AssetBus::MultiHandler::BusDisconnect(asset.GetId());
        if (shader.get() == nullptr)
        {
            slot->m_state = NextShaderAssetState(slot->m_state, ShaderAssetEvent::AssetError);
            slot->m_asset = {};
            AZ_Warning(LogWindow, false,
                "The Effekseer shader asset for '%s' loaded but created no shader; the next play retries.",
                slot->m_productPath.data());
            return;
        }

        slot->m_shader = shader;
        slot->m_state = NextShaderAssetState(slot->m_state, ShaderAssetEvent::AssetReady);
    }

    void EffekseerFeatureProcessor::OnAssetError(AZ::Data::Asset<AZ::Data::AssetData> asset)
    {
        ShaderSlot* slot = FindSlotForAssetId(asset.GetId());
        if (slot == nullptr)
        {
            return;
        }

        slot->m_state = NextShaderAssetState(slot->m_state, ShaderAssetEvent::AssetError);
        slot->m_asset = {};
        AZ::Data::AssetBus::MultiHandler::BusDisconnect(asset.GetId());
        AZ_Warning(LogWindow, false,
            "The Effekseer shader asset for '%s' failed to load; the next play retries.",
            slot->m_productPath.data());
    }

    void EffekseerFeatureProcessor::RearmShaderRequests()
    {
        for (ShaderSlot* slot : { &m_particleShaderSlot, &m_modelShaderSlot })
        {
            const ShaderAssetState next = NextShaderAssetState(slot->m_state, ShaderAssetEvent::Rearm);
            if (next != slot->m_state)
            {
                slot->m_state = next;
                slot->m_asset = {};
            }
        }
    }

    AZ::RHI::Ptr<AZ::RPI::DynamicDrawContext> EffekseerFeatureProcessor::CreatePassDrawContext(
        const AZ::Data::Instance<AZ::RPI::Shader>& shader,
        AZStd::vector<AZ::RPI::DynamicDrawContext::VertexChannel> vertexChannels,
        AZ::RPI::RasterPass* pass,
        const char* contextName)
    {
        AZ::RPI::DynamicDrawInterface* dynamicDraw = AZ::RPI::DynamicDrawInterface::Get();
        if (dynamicDraw == nullptr || shader.get() == nullptr || pass == nullptr)
        {
            return nullptr;
        }

        AZ::RHI::Ptr<AZ::RPI::DynamicDrawContext> drawContext = dynamicDraw->CreateDynamicDrawContext();
        if (drawContext == nullptr)
        {
            return nullptr;
        }

        drawContext->InitShader(shader);
        drawContext->InitVertexFormat(vertexChannels);

        drawContext->AddDrawStateOptions(
            AZ::RPI::DynamicDrawContext::DrawStateOptions::PrimitiveType |
            AZ::RPI::DynamicDrawContext::DrawStateOptions::DepthState |
            AZ::RPI::DynamicDrawContext::DrawStateOptions::BlendMode |
            AZ::RPI::DynamicDrawContext::DrawStateOptions::FaceCullMode);

        drawContext->SetOutputScope(pass);
        drawContext->InitDrawListTag(pass->GetDrawListTag());
        drawContext->EndInit();

        if (!drawContext->IsReady())
        {
            AZ_Warning(LogWindow, false,
                "The Effekseer %s draw context for pass '%s' failed to initialise; its particles will not "
                "render in that pass.", contextName, pass->GetPathName().GetCStr());
            return nullptr;
        }

        return drawContext;
    }

    void EffekseerFeatureProcessor::EnsureDrawContext(PassEntry& entry)
    {
        if (entry.m_drawContext != nullptr)
        {
            return;
        }

        if (!EnsureShader())
        {
            return;
        }

        entry.m_drawContext = CreatePassDrawContext(
            m_particleShaderSlot.m_shader,
            {
                { "POSITION", AZ::RHI::Format::R32G32B32_FLOAT },
                { "COLOR", AZ::RHI::Format::R8G8B8A8_UNORM },
                { "NORMAL", AZ::RHI::Format::R8G8B8A8_UNORM },
                { "TEXCOORD0", AZ::RHI::Format::R32G32_FLOAT },
                { "TEXCOORD1", AZ::RHI::Format::R32G32_FLOAT },
                { "TEXCOORD2", AZ::RHI::Format::R32_FLOAT },
                { "TEXCOORD3", AZ::RHI::Format::R32G32_FLOAT },
                { "TEXCOORD4", AZ::RHI::Format::R32G32_FLOAT },
                { "TEXCOORD5", AZ::RHI::Format::R32G32_FLOAT },
                { "TEXCOORD6", AZ::RHI::Format::R32G32_FLOAT },
                { "TEXCOORD7", AZ::RHI::Format::R32_FLOAT },
                { "TEXCOORD8", AZ::RHI::Format::R8G8B8A8_UNORM },
            },
            entry.m_pass.get(),
            "particle");
    }

    void EffekseerFeatureProcessor::EnsureModelDrawContext(PassEntry& entry)
    {
        if (entry.m_modelDrawContext != nullptr)
        {
            return;
        }

        if (!EnsureModelShader())
        {
            return;
        }

        entry.m_modelDrawContext = CreatePassDrawContext(
            m_modelShaderSlot.m_shader,
            {
                { "POSITION", AZ::RHI::Format::R32G32B32_FLOAT },
                { "NORMAL", AZ::RHI::Format::R32G32B32_FLOAT },
                { "TEXCOORD0", AZ::RHI::Format::R32G32_FLOAT },
                { "COLOR", AZ::RHI::Format::R8G8B8A8_UNORM },
            },
            entry.m_pass.get(),
            "model");
    }

    bool EffekseerFeatureProcessor::UpdateBackground(PassEntry& entry)
    {
        auto clearBackground = [this, &entry]()
        {
            if (entry.m_backgroundTexture)
            {
                entry.m_backgroundTexture.Reset();
            }
            entry.m_backgroundImageView = nullptr;
            m_renderer->SetBackground(nullptr);
        };

        if (entry.m_pass == nullptr)
        {
            clearBackground();
            return false;
        }

        if (entry.m_backgroundAttachment == nullptr)
        {
            if (AZ::RPI::PassAttachmentBinding* binding = entry.m_pass->FindAttachmentBinding(AZ::Name(BackgroundAttachmentName)))
            {
                entry.m_backgroundAttachment = binding->GetAttachment();
            }
            if (entry.m_backgroundAttachment == nullptr)
            {
                if (entry.m_drewOnce && !m_loggedMissingBackground)
                {
                    m_loggedMissingBackground = true;
                    AZ_Warning(LogWindow, false,
                        "The Effekseer pass '%s' does not own the '%s' attachment, so the scene colour cannot "
                        "be captured. Refraction materials draw their colour without the background distortion; "
                        "rebuild the gem assets to update the pass.",
                        entry.m_pass->GetPathName().GetCStr(), BackgroundAttachmentName);
                }
                clearBackground();
                return false;
            }
        }

        auto* attachmentImage =
            azrtti_cast<AZ::RPI::AttachmentImage*>(entry.m_backgroundAttachment->m_importedResource.get());
        if (attachmentImage == nullptr || attachmentImage->GetImageView() == nullptr)
        {
            clearBackground();
            return false;
        }

        if (entry.m_backgroundImageView != attachmentImage->GetImageView())
        {
            entry.m_backgroundImageView = attachmentImage->GetImageView();
            entry.m_backgroundTexture = Effekseer::Backend::TextureRef(
                aznew Rendering::AtomTexture(
                    AZ::Data::Instance<AZ::RPI::Image>(attachmentImage), attachmentImage->GetImageView()));
        }
        m_renderer->SetBackground(entry.m_backgroundTexture);
        return true;
    }

    void EffekseerFeatureProcessor::UpdateSceneDepth(
        PassEntry& entry, const AZ::RPI::ViewPtr& view, bool depthIsReversed)
    {
        const AZ::RPI::PassAttachmentBinding* depthBinding =
            entry.m_pass->FindAttachmentBinding(AZ::Name("DepthInput"));
        if (depthBinding == nullptr || depthBinding->GetAttachment() == nullptr)
        {
            m_renderer->SetDepthImageView(nullptr);
            m_renderer->SetDepth(nullptr, {});
            return;
        }

        if (entry.m_backgroundAttachment == nullptr)
        {
            if (AZ::RPI::PassAttachmentBinding* backgroundBinding =
                    entry.m_pass->FindAttachmentBinding(AZ::Name(BackgroundAttachmentName)))
            {
                entry.m_backgroundAttachment = backgroundBinding->GetAttachment();
            }
        }
        if (depthBinding->GetAttachment() == entry.m_backgroundAttachment)
        {
            m_renderer->SetDepthImageView(nullptr);
            m_renderer->SetDepth(nullptr, {});
            return;
        }

        if (m_depthGateTexture == nullptr)
        {
            m_depthGateTexture = Effekseer::Backend::TextureRef(
                aznew Rendering::AtomTexture(nullptr, nullptr));
        }

        EffekseerRenderer::DepthReconstructionParameter reconstruction;
        float nearClip = 1.0f;
        float farClip = 1000.0f;
        const AZ::Data::Instance<AZ::RPI::ShaderResourceGroup> viewSrg = view->GetShaderResourceGroup();
        if (viewSrg != nullptr)
        {
            static AZ::RHI::ShaderInputNameIndex nearIndex("m_nearClip");
            static AZ::RHI::ShaderInputNameIndex farIndex("m_farClip");
            nearClip = viewSrg->GetConstant<float>(nearIndex);
            farClip = viewSrg->GetConstant<float>(farIndex);
        }
        reconstruction = EffekseerGem::ComputeDepthReconstruction(nearClip, farClip, depthIsReversed);

        const AZ::RHI::ImageView* depthImageView = nullptr;
        if (auto* rasterPass = azrtti_cast<Rendering::EffekseerRasterPass*>(entry.m_pass.get()))
        {
            depthImageView = rasterPass->GetDepthImageView();
        }
        m_renderer->SetDepthImageView(depthImageView);

        m_renderer->SetDepth(m_depthGateTexture, reconstruction);
    }

    AZ::RPI::DynamicDrawContext* EffekseerFeatureProcessor::GetOrCreateMaterialDrawContext(
        const AZ::Data::Instance<AZ::RPI::Shader>& shader)
    {
        PassEntry* entry = m_drawingEntry;
        if (entry == nullptr || entry->m_pass == nullptr || shader.get() == nullptr)
        {
            return nullptr;
        }

        if (auto it = entry->m_materialDrawContexts.find(shader.get()); it != entry->m_materialDrawContexts.end())
        {
            return it->second.get();
        }

        AZ::RHI::Ptr<AZ::RPI::DynamicDrawContext> drawContext = CreatePassDrawContext(
            shader,
            {
                { "POSITION", AZ::RHI::Format::R32G32B32_FLOAT },
                { "COLOR", AZ::RHI::Format::R8G8B8A8_UNORM },
                { "NORMAL", AZ::RHI::Format::R8G8B8A8_UNORM },
                { "TANGENT", AZ::RHI::Format::R8G8B8A8_UNORM },
                { "TEXCOORD0", AZ::RHI::Format::R32G32_FLOAT },
                { "TEXCOORD1", AZ::RHI::Format::R32G32_FLOAT },
                { "TEXCOORD2", AZ::RHI::Format::R32G32_FLOAT },
                { "TEXCOORD3", AZ::RHI::Format::R32G32B32A32_FLOAT },
                { "TEXCOORD4", AZ::RHI::Format::R32G32B32A32_FLOAT },
            },
            entry->m_pass.get(),
            "material");
        if (drawContext == nullptr)
        {
            return nullptr;
        }

        auto inserted = entry->m_materialDrawContexts.emplace(shader.get(), AZStd::move(drawContext));
        return inserted.first->second.get();
    }

    void EffekseerFeatureProcessor::OnBeginPrepareRender()
    {
        if (!m_runtimeInitialized || m_manager == nullptr || m_renderer == nullptr)
        {
            return;
        }

        if (m_passEntries.empty() && !m_loggedNoPass)
        {
            m_loggedNoPass = true;
            AZ_Warning(LogWindow, false,
                "No scene pipeline contains the Effekseer pass, so Effekseer effects will not render. "
                "The pass is inserted into every pipeline that has a '%s' pass; check that the project uses "
                "the standard Atom render pipeline.", AnchorPassName);
        }

        bool distortionActive = false;
        bool anyVisiblePlaying = false;
        for (const auto& [handle, instance] : m_instances)
        {
            if (!instance.m_visible || instance.m_effect == nullptr)
            {
                continue;
            }
            anyVisiblePlaying = true;
            Effekseer::Effect* effect = instance.m_effect.Get();
            auto cached = m_effectDistortionCache.find(effect);
            bool effectDistorts = false;
            if (cached != m_effectDistortionCache.end())
            {
                effectDistorts = cached->second;
            }
            else
            {
                effectDistorts = EffectHasDistortionNode(*effect);
                m_effectDistortionCache[effect] = effectDistorts;
            }
            if (effectDistorts)
            {
                distortionActive = true;
                break;
            }
        }

        for (PassEntry& entry : m_passEntries)
        {
            if (entry.m_pipeline == nullptr)
            {
                continue;
            }

            AZ::RPI::Ptr<AZ::RPI::Pass> current = entry.m_pipeline->FindFirstPass(AZ::Name(entry.m_passName));
            if (current.get() != entry.m_pass.get())
            {
                entry.m_pass = azrtti_cast<AZ::RPI::RasterPass*>(current.get());
                entry.m_drawContext = nullptr;
                entry.m_modelDrawContext = nullptr;
                entry.m_materialDrawContexts.clear();
                entry.m_backgroundAttachment = nullptr;
                entry.m_backgroundTexture.Reset();
                entry.m_backgroundImageView = nullptr;
                entry.m_copyPass = entry.m_isPrepass
                    ? nullptr
                    : entry.m_pipeline->FindFirstPass(AZ::Name(BackgroundCopyPassName));
                entry.m_gpuComputePass = entry.m_isPrepass
                    ? entry.m_pipeline->FindFirstPass(AZ::Name(GpuComputePassName))
                    : nullptr;
            }

            if (entry.m_pass != nullptr && entry.m_copyPass != nullptr)
            {
                auto* effekseerPass = azrtti_cast<Rendering::EffekseerRasterPass*>(entry.m_pass.get());
                AZ::RPI::Ptr<AZ::RPI::PassAttachment> ownedBackground =
                    effekseerPass != nullptr ? effekseerPass->GetOwnedBackgroundAttachment() : nullptr;
                if (entry.m_backgroundAttachment != nullptr && entry.m_backgroundAttachment != ownedBackground)
                {
                    entry.m_backgroundAttachment = nullptr;
                }
                if (auto* copyPass = azrtti_cast<Rendering::EffekseerBackgroundCopyPass*>(entry.m_copyPass.get()))
                {
                    copyPass->BindBackground(ownedBackground);
                }
            }

            const bool multisampled =
                entry.m_pipeline != nullptr &&
                entry.m_pipeline->GetRenderSettings().m_multisampleState.m_samples > 1;
            if (entry.m_pass != nullptr)
            {
                entry.m_pass->SetEnabled(anyVisiblePlaying && (entry.m_isPrepass || (distortionActive && !multisampled)));
            }

            if (entry.m_gpuComputePass != nullptr)
            {
                entry.m_gpuComputePass->SetEnabled(anyVisiblePlaying);
            }

            if (entry.m_copyPass != nullptr)
            {
                entry.m_copyPass->SetEnabled(anyVisiblePlaying && distortionActive && !multisampled);
            }

            if (entry.m_pass == nullptr || !anyVisiblePlaying || !entry.m_pass->IsEnabled())
            {
                continue;
            }

            AZ::RPI::ViewPtr view = entry.m_pass->GetView();
            if (view == nullptr)
            {
                continue;
            }

            EnsureDrawContext(entry);
            if (entry.m_drawContext == nullptr || !entry.m_drawContext->IsReady())
            {
                continue;
            }

            uint32_t width = 0;
            uint32_t height = 0;
            if (const AZ::RPI::PassAttachmentBinding* colorBinding = entry.m_pass->FindAttachmentBinding(AZ::Name("ColorInputOutput")))
            {
                if (const AZ::RPI::PassAttachment* attachment = colorBinding->GetAttachment().get())
                {
                    width = attachment->m_descriptor.m_image.m_size.m_width;
                    height = attachment->m_descriptor.m_image.m_size.m_height;
                }
            }

            m_renderer->SetRenderTarget(entry.m_drawContext.get());

            m_drawingEntry = &entry;

            EnsureModelDrawContext(entry);
            m_renderer->SetModelRenderTarget(entry.m_modelDrawContext.get());

            m_renderer->SetViewport(0, 0, width, height);
            m_renderer->SetCameraMatrix(ToEffekseerMatrix(view->GetWorldToViewMatrix()));
            m_renderer->SetProjectionMatrix(ToEffekseerMatrix(view->GetViewToClipMatrix()));
            m_renderer->SetWorldToClipMatrix(view->GetWorldToClipMatrix());
            m_renderer->SetViewMatrix(view->GetWorldToViewMatrix());
            const bool depthIsReversed = IsReverseDepthProjection(view->GetViewToClipMatrix());
            m_renderer->SetDepthIsReversed(depthIsReversed);
            UpdateSceneDepth(entry, view, depthIsReversed);

            if (entry.m_isPrepass)
            {
                if (Rendering::GpuParticleBackend* gpuParticles = m_renderer->GetGpuParticles())
                {
                    gpuParticles->SetDrawPass(entry.m_pass.get());
                    gpuParticles->SetDepthIsReversed(depthIsReversed);
                    if (auto* effekseerPass = azrtti_cast<Rendering::EffekseerRasterPass*>(entry.m_pass.get()))
                    {
                        effekseerPass->SetBackend(gpuParticles);
                    }
                }
            }

            if (entry.m_isPrepass)
            {
                m_renderer->SetBackground(nullptr);
            }
            else
            {
                UpdateBackground(entry);
            }

            if (!m_renderer->BeginRendering())
            {
                if (!m_loggedBeginRenderingFailure)
                {
                    m_loggedBeginRenderingFailure = true;
                    AZ_Warning(LogWindow, false,
                        "Effekseer could not begin rendering into pass '%s' (the draw context is not ready). "
                        "Effects will not render until the pass and its shader initialise successfully.",
                        entry.m_pass->GetPathName().GetCStr());
                }
                continue;
            }
            entry.m_drewOnce = true;

            Effekseer::Manager::DrawParameter drawParameter;
            drawParameter.ViewProjectionMatrix = ToEffekseerMatrix(view->GetWorldToClipMatrix());

            drawParameter.CameraCullingMask = m_manager->GetCameraCullingMaskToShowAllEffects();

            float nearDistance = 0.0f;
            float farDistance = 0.0f;
            if (ExtractNearFar(view->GetViewToClipMatrix(), nearDistance, farDistance))
            {
                drawParameter.ZNear = nearDistance;
                drawParameter.ZFar = farDistance;
            }

            const AZ::Matrix4x4& viewToWorld = view->GetViewToWorldMatrix();
            const AZ::Vector3 cameraPosition = viewToWorld.GetTranslation();
            drawParameter.CameraPosition =
                Effekseer::Vector3D(cameraPosition.GetX(), cameraPosition.GetY(), cameraPosition.GetZ());

            const AZ::Vector3 cameraBack(viewToWorld.GetRow(2));
            const AZ::Vector3 cameraFront = -cameraBack.GetNormalizedSafe();
            drawParameter.CameraFrontDirection =
                Effekseer::Vector3D(cameraFront.GetX(), cameraFront.GetY(), cameraFront.GetZ());

            m_renderer->GetImpl()->SetCameraParameter(
                drawParameter.CameraFrontDirection, drawParameter.CameraPosition);

            Effekseer::Manager::LayerParameter layerParameter;
            layerParameter.ViewerPosition = drawParameter.CameraPosition;
            for (int32_t layer = 0; layer < Effekseer::Manager::LayerCount; ++layer)
            {
                m_manager->SetLayerParameter(layer, layerParameter);
            }

            drawParameter.IsSortingEffectsEnabled = m_instances.size() > 1;

            bool anyNormal = false;
            bool anyWireframe = false;
            for (const auto& instanceEntry : m_instances)
            {
                const EffectInstance& instance = instanceEntry.second;
                const DrawGroup group = ResolveDrawGroup(instance.m_visible, instance.m_stopped, instance.m_wireframe);
                anyNormal |= group == DrawGroup::Normal;
                anyWireframe |= group == DrawGroup::Wireframe;
            }

            const auto applyShown = [this](auto&& shownFor)
            {
                for (const bool stoppedPass : { true, false })
                {
                    for (const auto& instanceEntry : m_instances)
                    {
                        if (instanceEntry.second.m_stopped == stoppedPass)
                        {
                            m_manager->SetShown(instanceEntry.second.m_managerHandle, shownFor(instanceEntry.second));
                        }
                    }
                }
            };

            const auto drawGroup = [this, &drawParameter, &applyShown, &entry](DrawGroup drawnGroup)
            {
                applyShown([drawnGroup](const EffectInstance& instance)
                {
                    return ResolveDrawGroup(instance.m_visible, instance.m_stopped, instance.m_wireframe) == drawnGroup;
                });
                m_renderer->SetRenderMode(
                    drawnGroup == DrawGroup::Wireframe ? Effekseer::RenderMode::Wireframe : Effekseer::RenderMode::Normal);
                if (entry.m_isPrepass)
                {
                    m_manager->Draw(drawParameter);
                }
                else
                {
                    for (const auto& [effectHandle, instance] : m_instances)
                    {
                        if (!instance.m_visible || instance.m_effect == nullptr || instance.m_managerHandle < 0)
                        {
                            continue;
                        }
                        const auto cached =
                            m_effectDistortionCache.find(instance.m_effect.Get());
                        if (cached != m_effectDistortionCache.end() && cached->second)
                        {
                            m_manager->DrawHandle(instance.m_managerHandle, drawParameter);
                        }
                    }
                }
            };

            m_renderer->SetDrawPhase(entry.m_isPrepass
                ? Rendering::AtomRenderer::DrawPhase::Background
                : Rendering::AtomRenderer::DrawPhase::Refraction);

            if (anyNormal || !anyWireframe)
            {
                drawGroup(DrawGroup::Normal);
            }
            if (anyWireframe)
            {
                drawGroup(DrawGroup::Wireframe);
            }

            applyShown([](const EffectInstance& instance)
            {
                return instance.m_visible;
            });

            m_renderer->SetDrawPhase(Rendering::AtomRenderer::DrawPhase::All);
            m_renderer->EndRendering();
        }

        m_drawingEntry = nullptr;
    }

    void EffekseerFeatureProcessor::OnTick(float deltaTime, AZ::ScriptTimePoint)
    {
        if (!m_runtimeInitialized || m_manager == nullptr)
        {
            return;
        }

        if (Rendering::GpuParticleBackend* gpuParticles = m_renderer->GetGpuParticles())
        {
            gpuParticles->DiscardPendingWork();
        }

        RebuildCollisionGate();

        if (EffekseerSceneLighting* lighting = EffekseerSceneLighting::GetInstance())
        {
            lighting->RefreshIfDue();
            const EffekseerLightState& state = lighting->GetSnapshot();
            if (!m_lightStateValid || !SameLightState(m_lightState, state))
            {
                ApplySceneLight(state);
                m_lightState = state;
                m_lightStateValid = true;
            }
        }

        constexpr float MaximumSimulationStepSeconds = 0.1f;
        const float simulationDelta = deltaTime > 0.0f
            ? AZStd::GetMin(deltaTime, MaximumSimulationStepSeconds)
            : 0.0f;

        float simulationFrames = simulationDelta * 60.0f;
        while (simulationFrames >= 1.0f)
        {
            m_manager->Update(1.0f);
            simulationFrames -= 1.0f;
        }
        if (simulationFrames > 0.0f)
        {
            m_manager->Update(simulationFrames);
        }

        if (m_liveLinkServer != nullptr)
        {
            Effekseer::ManagerRef managers[] = { m_manager };
            m_liveLinkServer->Update(managers, 1);
        }

        ++m_tickIndex;

        m_rendererTime += simulationDelta;
        m_renderer->SetTime(static_cast<float>(m_rendererTime));

        for (auto it = m_instances.begin(); it != m_instances.end();)
        {
            EffectInstance& instance = it->second;

            if (!instance.m_stopped && m_tickIndex - instance.m_lastOwnerPingTick > OrphanPingTicks)
            {
                if (instance.m_managerHandle >= 0)
                {
                    m_manager->StopEffect(instance.m_managerHandle);
                    m_manager->SetShown(instance.m_managerHandle, false);
                }
                it = m_instances.erase(it);
                continue;
            }

            if (instance.m_stopped && m_tickIndex - instance.m_stoppedSinceTick > StoppedGraceTicks)
            {
                it = m_instances.erase(it);
                continue;
            }

            instance.m_playback.m_playbackSeconds = AdvancePlaybackTime(instance.m_playback.m_playbackSeconds,
                simulationDelta, instance.m_speed, instance.m_paused, instance.m_stopped);

            if (instance.m_loop && instance.m_designerLoop && !instance.m_paused && !instance.m_stopped)
            {
                const double loopSeconds =
                    static_cast<double>(instance.m_loopEndFrame - instance.m_loopStartFrame) / 60.0;
                const float speed = instance.m_speed > 0.0f ? instance.m_speed : 0.0f;
                instance.m_loopElapsedSeconds += static_cast<double>(simulationDelta) * static_cast<double>(speed);
                if (loopSeconds > 0.0 && instance.m_loopElapsedSeconds >= loopSeconds && RestartInstance(instance))
                {
                    ++it;
                    continue;
                }
            }

            if (m_manager->Exists(instance.m_managerHandle))
            {
                ++it;
                continue;
            }

            if (instance.m_loop && instance.m_effect != nullptr && RestartInstance(instance))
            {
                ++it;
                continue;
            }

            it = m_instances.erase(it);
        }
    }

    Effekseer::EffectRef EffekseerFeatureProcessor::GetOrCreateEffect(
        const AZ::Data::Asset<EffekseerEffectAsset>& effectAsset)
    {
        const AZ::Uuid& assetGuid = effectAsset.GetId().m_guid;
        if (auto it = m_effectCache.find(assetGuid); it != m_effectCache.end())
        {
            return it->second;
        }

        if (!effectAsset.IsReady() || effectAsset->m_effectData.empty())
        {
            return nullptr;
        }

        m_atomTextureLoader->SetEffectAsset(effectAsset);
        if (m_atomModelLoader != nullptr)
        {
            m_atomModelLoader->SetEffectAsset(effectAsset);
        }
        if (m_atomCurveLoader != nullptr)
        {
            m_atomCurveLoader->SetEffectAsset(effectAsset);
        }
        if (m_atomMaterialLoader != nullptr)
        {
            m_atomMaterialLoader->SetEffectAsset(effectAsset);
        }
        if (m_atomSoundLoader != nullptr)
        {
            m_atomSoundLoader->SetEffectAsset(effectAsset);
        }
        auto padded = MakePaddedEffectData(effectAsset->m_effectData.data(), effectAsset->m_effectData.size());
        Effekseer::EffectRef effect = Effekseer::Effect::Create(
            m_manager,
            padded.data(),
            static_cast<int32_t>(effectAsset->m_effectData.size()));
        m_atomTextureLoader->ClearEffectAsset();
        if (m_atomModelLoader != nullptr)
        {
            m_atomModelLoader->ClearEffectAsset();
        }
        if (m_atomCurveLoader != nullptr)
        {
            m_atomCurveLoader->ClearEffectAsset();
        }
        if (m_atomMaterialLoader != nullptr)
        {
            m_atomMaterialLoader->ClearEffectAsset();
        }
        if (m_atomSoundLoader != nullptr)
        {
            m_atomSoundLoader->ClearEffectAsset();
        }

        if (effect == nullptr)
        {
            AZ_Error(LogWindow, false,
                "Effekseer rejected the cooked effect data for '%s'. The asset may have been produced by an "
                "incompatible Effekseer version.", effectAsset.GetHint().c_str());
            return nullptr;
        }

        const int64_t overrun = static_cast<const Effekseer::EffectImplemented*>(effect.Get())->GetLoadDataOverrun();
        if (overrun > 0)
        {
            if (overrun > static_cast<int64_t>(EffectDataPaddingBytes))
            {
                AZ_Error(LogWindow, false,
                    "Effect '%s' is malformed: its node data overran the file by %lld bytes.",
                    effectAsset.GetHint().c_str(), overrun);
                return nullptr;
            }
            AZ_Warning(LogWindow, false,
                "Effect '%s' ends %lld bytes earlier than its declared format version requires "
                "(an alpha-era Effekseer designer file). Missing fields default to zero; re-export it "
                "from the current designer for a clean file.",
                effectAsset.GetHint().c_str(), overrun);
        }

        if (m_renderer != nullptr)
        {
            const Effekseer::Backend::GraphicsDeviceRef graphicsDevice = m_renderer->GetGraphicsDevice();
            for (int32_t modelIndex = 0; modelIndex < effect->GetModelCount(); ++modelIndex)
            {
                EnsureModelUploaded(effect->GetModel(modelIndex).Get(), graphicsDevice.Get());
            }
            for (int32_t modelIndex = 0; modelIndex < effect->GetProceduralModelCount(); ++modelIndex)
            {
                EnsureModelUploaded(effect->GetProceduralModel(modelIndex).Get(), graphicsDevice.Get());
            }
        }

        if (m_liveLinkServer != nullptr)
        {
            const std::u16string key = ToLiveLinkKey(effectAsset.GetHint());
            m_liveLinkServer->Register(key.c_str(), effect);
        }

        {
            EffekseerEffectReport report;
            AZStd::string reportError;
            if (BuildEffectReport(
                    effectAsset->m_effectData.data(), effectAsset->m_effectData.size(), report, reportError))
            {
                const AZStd::vector<AZStd::string> missing = report.GetMissingFeatures();
                if (!missing.empty())
                {
                    AZStd::string list;
                    for (const AZStd::string& feature : missing)
                    {
                        if (!list.empty())
                        {
                            list += ", ";
                        }
                        list += feature;
                    }
                    AZ_Warning(LogWindow, false,
                        "Effect '%s' uses features this release does not draw: %s. Those nodes are skipped; "
                        "the rest of the effect plays.",
                        effectAsset.GetHint().c_str(), list.c_str());
                }
            }
            else
            {
                AZ_TracePrintf(LogWindow, "Effect '%s' could not be summarised: %s\n",
                    effectAsset.GetHint().c_str(), reportError.c_str());
            }
        }

        for (int32_t modelIndex = 0; modelIndex < effect->GetModelCount(); ++modelIndex)
        {
            if (effect->GetModel(modelIndex) == nullptr)
            {
                AZ_Warning(LogWindow, false,
                    "Effect '%s' references model '%s', which could not be loaded. Model particles using it will "
                    "not be drawn; the model loader's warnings above name the reason.",
                    effectAsset.GetHint().c_str(), FromUtf16(effect->GetModelPath(modelIndex)).c_str());
            }
        }

        if (!EffectHasRenderableNode(*effect.Get()))
        {
            AZ_Warning(LogWindow, false,
                "Effect '%s' has no node this release can draw. It will play but stay invisible. ",
                effectAsset.GetHint().c_str());
        }

        m_effectCache.emplace(assetGuid, effect);
        return effect;
    }

    void EffekseerFeatureProcessor::ApplyTransform(EffectInstance& instance) const
    {
        if (instance.m_managerHandle < 0 || m_manager == nullptr)
        {
            return;
        }

        Effekseer::Matrix43 matrix = ToEffekseerMatrix(instance.m_transform);
        if (!AZ::IsClose(instance.m_scale, 1.0f, 1e-4f))
        {
            for (int row = 0; row < 3; ++row)
            {
                for (int column = 0; column < 3; ++column)
                {
                    matrix.Value[row][column] *= instance.m_scale;
                }
            }
        }

        m_manager->SetMatrix(instance.m_managerHandle, matrix);
    }

    int32_t ResolvePlayStartFrame(const Effekseer::EffectRef& effect, AZ::u32 startFrame)
    {
        if (effect == nullptr || startFrame == 0)
        {
            return static_cast<int32_t>(startFrame);
        }

        const Effekseer::EffectTerm term = effect->CalculateTerm();
        if (static_cast<int64_t>(startFrame) < static_cast<int64_t>(term.TermMax))
        {
            return static_cast<int32_t>(startFrame);
        }

        AZ_WarningOnce(LogWindow, false,
            "Effekseer start frame %u is at or past the effect's last frame (%d); the play starts at "
            "frame 0 instead so the effect can render.",
            startFrame, term.TermMax);
        return 0;
    }

    bool EffekseerFeatureProcessor::RestartInstance(EffectInstance& instance)
    {
        if (m_manager == nullptr || instance.m_effect == nullptr)
        {
            return false;
        }

        RearmShaderRequests();

        Effekseer::Manager::PlayParameter playParameter;
        playParameter.Effect = instance.m_effect;
        playParameter.StartFrame = instance.m_designerLoop ? instance.m_loopStartFrame : 0;
        for (const Effekseer::ModelRef& model : instance.m_externalModels)
        {
            Effekseer::ExternalModel externalModel;
            externalModel.Model = model;
            playParameter.ExternalModels.push_back(externalModel);
        }

        instance.m_managerHandle = m_manager->Play(playParameter);
        if (instance.m_managerHandle < 0)
        {
            AZ_WarningOnce(LogWindow, false,
                "Effekseer could not restart a looping effect (the manager's instance pool is full). "
                "Looping is stopped for that instance.");
            return false;
        }

        ApplyTransform(instance);
        ApplyInstanceParameters(instance);
        instance.m_loopElapsedSeconds = 0.0;
        instance.m_playback.m_playbackSeconds = 0.0f;
        m_manager->SetUserData(instance.m_managerHandle, &instance.m_playback);
        if (instance.m_designerLoop && !instance.m_loggedLoopRestart)
        {
            instance.m_loggedLoopRestart = true;
            AZ_TracePrintf(LogWindow, "Restarting designer loop at frame %d (range %d..%d).\n",
                instance.m_loopStartFrame, instance.m_loopStartFrame, instance.m_loopEndFrame);
        }
        return true;
    }

    bool EffekseerFeatureProcessor::BuildExternalModels(
        const EffectPlayParams& params, AZStd::vector<Effekseer::ModelRef>& outModels)
    {
        outModels.clear();
        if (params.m_externalModels.empty())
        {
            return true;
        }

        if (m_atomModelLoader == nullptr)
        {
            AZ_WarningOnce(LogWindow, false,
                "The effect references external models, but the model loader is unavailable; it plays without "
                "them.");
            return false;
        }

        for (const AZ::Data::Asset<EffekseerModelAsset>& asset : params.m_externalModels)
        {
            if (!asset.IsReady() || asset->m_modelData.empty())
            {
                AZ_WarningOnce(LogWindow, false,
                    "The effect references external model '%s', which is not loaded. The effect plays without "
                    "external models; assign a cooked .efkmodel asset.",
                    asset.GetHint().c_str());
                outModels.clear();
                return false;
            }

            const AZ::Uuid& guid = asset.GetId().m_guid;
            if (auto cached = m_externalModelCache.find(guid); cached != m_externalModelCache.end())
            {
                outModels.push_back(cached->second);
                continue;
            }

            Effekseer::ModelRef model = m_atomModelLoader->Load(
                asset->m_modelData.data(), static_cast<int32_t>(asset->m_modelData.size()));
            if (model == nullptr)
            {
                AZ_Warning(LogWindow, false, "External model '%s' could not be built.", asset.GetHint().c_str());
                outModels.clear();
                return false;
            }

            m_externalModelCache.emplace(guid, model);
            outModels.push_back(model);
        }

        return true;
    }

    void EffekseerFeatureProcessor::ApplyInstanceParameters(EffectInstance& instance)
    {
        if (m_manager == nullptr || instance.m_managerHandle < 0)
        {
            return;
        }

        m_manager->SetSpeed(instance.m_managerHandle, instance.m_speed);
        m_manager->SetAllColor(instance.m_managerHandle, ToEffekseerColor(instance.m_color));

        if (instance.m_layer != 0)
        {
            m_manager->SetLayer(
                instance.m_managerHandle,
                static_cast<int32_t>(AZStd::min(instance.m_layer, static_cast<AZ::u32>(Effekseer::Manager::LayerCount) - 1)));
        }

        if (instance.m_randomSeed != 0)
        {
            m_manager->SetRandomSeed(instance.m_managerHandle, instance.m_randomSeed);
        }

        if (instance.m_applyDynamicInputs)
        {
            for (size_t index = 0; index < instance.m_dynamicInputs.size(); ++index)
            {
                m_manager->SetDynamicInput(
                    instance.m_managerHandle, static_cast<int32_t>(index), instance.m_dynamicInputs[index]);
            }
        }

        if (instance.m_hasTargetLocation)
        {
            m_manager->SetTargetLocation(
                instance.m_managerHandle,
                Effekseer::Vector3D(
                    instance.m_targetLocation.GetX(), instance.m_targetLocation.GetY(), instance.m_targetLocation.GetZ()));
        }

        m_manager->SetPaused(instance.m_managerHandle, instance.m_paused);
    }

    EffectHandle EffekseerFeatureProcessor::PlayEffect(
        const AZ::Data::Asset<EffekseerEffectAsset>& effectAsset,
        const AZ::Transform& transform,
        const EffectPlayParams& params,
        AZStd::string* outError)
    {
        const auto fail = [outError](const char* message)
        {
            if (outError != nullptr)
            {
                *outError = message;
            }
            return InvalidEffectHandle;
        };

        if (!m_runtimeInitialized || m_manager == nullptr)
        {
            return fail("the Effekseer runtime for this scene is not initialised (the renderer failed to create)");
        }

        RearmShaderRequests();

        if (!effectAsset.IsReady())
        {
            return fail("the effect asset is not loaded");
        }

        if (effectAsset->m_effectData.empty())
        {
            return fail("the effect asset contains no effect data");
        }

        Effekseer::EffectRef effect = GetOrCreateEffect(effectAsset);
        if (effect == nullptr)
        {
            return fail("Effekseer could not build the effect from the cooked data (see the log for details)");
        }

        AZStd::vector<Effekseer::ModelRef> externalModels;
        const bool useExternalModels = BuildExternalModels(params, externalModels) && !externalModels.empty();

        const bool useDesignerLoop = params.m_loop && effectAsset->m_designerLoop &&
            effectAsset->m_designerLoopEndFrame > effectAsset->m_designerLoopStartFrame;

        Effekseer::Manager::PlayParameter playParameter;
        playParameter.Effect = effect;
        playParameter.StartFrame = useDesignerLoop
            ? static_cast<int32_t>(effectAsset->m_designerLoopStartFrame)
            : ResolvePlayStartFrame(effect, params.m_startFrame);
        if (useExternalModels)
        {
            for (const Effekseer::ModelRef& model : externalModels)
            {
                Effekseer::ExternalModel externalModel;
                externalModel.Model = model;
                playParameter.ExternalModels.push_back(externalModel);
            }
        }

        const Effekseer::Handle managerHandle = m_manager->Play(playParameter);
        if (managerHandle < 0)
        {
            return fail("the Effekseer instance pool is exhausted");
        }

        EffectInstance instance;
        instance.m_effect = effect;
        instance.m_managerHandle = managerHandle;
        instance.m_transform = transform;
        instance.m_color = params.m_color;
        instance.m_scale = params.m_scale;
        instance.m_speed = params.m_speed;
        instance.m_loop = params.m_loop;
        instance.m_designerLoop = useDesignerLoop;
        if (useDesignerLoop)
        {
            instance.m_loopStartFrame = effectAsset->m_designerLoopStartFrame;
            instance.m_loopEndFrame = effectAsset->m_designerLoopEndFrame;
        }
        instance.m_loopElapsedSeconds = 0.0;
        instance.m_randomSeed = params.m_randomSeed;
        instance.m_layer = params.m_layer;
        instance.m_wireframe = params.m_wireframe;
        instance.m_collideWithWorld = params.m_collideWithWorld;
        instance.m_ownerEntity = params.m_ownerEntity;
        if (useExternalModels)
        {
            instance.m_externalModels = AZStd::move(externalModels);
        }
        instance.m_applyDynamicInputs = params.m_applyDynamicInputs;
        if (params.m_applyDynamicInputs)
        {
            instance.m_dynamicInputs = params.m_dynamicInputs;
        }
        instance.m_hasTargetLocation = params.m_hasTargetLocation;
        instance.m_targetLocation = params.m_targetLocation;
        instance.m_lastOwnerPingTick = m_tickIndex;

        ApplyTransform(instance);
        ApplyInstanceParameters(instance);

        if (m_nextHandle == InvalidEffectHandle)
        {
            ++m_nextHandle;
        }
        const EffectHandle handle = m_nextHandle++;
        const auto inserted = m_instances.emplace(handle, AZStd::move(instance));
        if (m_manager != nullptr)
        {
            m_manager->SetUserData(inserted.first->second.m_managerHandle, &inserted.first->second.m_playback);
        }
        return handle;
    }

    void EffekseerFeatureProcessor::StopEffect(EffectHandle handle, bool immediately)
    {
        auto it = m_instances.find(handle);
        if (it == m_instances.end() || m_manager == nullptr)
        {
            return;
        }

        if (it->second.m_managerHandle >= 0)
        {
            if (it->second.m_paused)
            {
                m_manager->SetPaused(it->second.m_managerHandle, false);
                it->second.m_paused = false;
            }

            m_manager->StopEffect(it->second.m_managerHandle);
            if (immediately)
            {
                m_manager->SetShown(it->second.m_managerHandle, false);
            }
        }

        if (immediately)
        {
            m_instances.erase(it);
        }
        else
        {
            it->second.m_loop = false;
            it->second.m_stopped = true;
            it->second.m_stoppedSinceTick = m_tickIndex;
        }
    }

    void EffekseerFeatureProcessor::PauseEffect(EffectHandle handle, bool paused)
    {
        auto it = m_instances.find(handle);
        if (it == m_instances.end() || m_manager == nullptr)
        {
            return;
        }

        it->second.m_paused = paused;
        m_manager->SetPaused(it->second.m_managerHandle, paused);
    }

    void EffekseerFeatureProcessor::SetEffectTransform(EffectHandle handle, const AZ::Transform& transform)
    {
        auto it = m_instances.find(handle);
        if (it == m_instances.end())
        {
            return;
        }

        it->second.m_transform = transform;
        ApplyTransform(it->second);
    }

    void EffekseerFeatureProcessor::SetEffectColor(EffectHandle handle, const AZ::Color& color)
    {
        auto it = m_instances.find(handle);
        if (it == m_instances.end() || m_manager == nullptr)
        {
            return;
        }

        it->second.m_color = color;
        m_manager->SetAllColor(it->second.m_managerHandle, ToEffekseerColor(color));
    }

    void EffekseerFeatureProcessor::SetEffectSpeed(EffectHandle handle, float speed)
    {
        auto it = m_instances.find(handle);
        if (it == m_instances.end() || m_manager == nullptr)
        {
            return;
        }

        it->second.m_speed = speed;
        m_manager->SetSpeed(it->second.m_managerHandle, speed);
    }

    void EffekseerFeatureProcessor::SetEffectScale(EffectHandle handle, float scale)
    {
        auto it = m_instances.find(handle);
        if (it == m_instances.end())
        {
            return;
        }

        it->second.m_scale = scale;
        ApplyTransform(it->second);
    }

    void EffekseerFeatureProcessor::SetEffectLoop(EffectHandle handle, bool loop)
    {
        auto it = m_instances.find(handle);
        if (it != m_instances.end())
        {
            it->second.m_loop = loop;
        }
    }

    void EffekseerFeatureProcessor::SetEffectDynamicInput(EffectHandle handle, AZ::u32 index, float value)
    {
        auto it = m_instances.find(handle);
        if (it == m_instances.end() || m_manager == nullptr || index >= it->second.m_dynamicInputs.size())
        {
            return;
        }

        it->second.m_dynamicInputs[index] = value;
        m_manager->SetDynamicInput(it->second.m_managerHandle, static_cast<int32_t>(index), value);
    }

    void EffekseerFeatureProcessor::SetEffectLayer(EffectHandle handle, AZ::u32 layer)
    {
        auto it = m_instances.find(handle);
        if (it == m_instances.end() || m_manager == nullptr)
        {
            return;
        }

        layer = AZStd::min(layer, static_cast<AZ::u32>(Effekseer::Manager::LayerCount) - 1);
        it->second.m_layer = layer;
        m_manager->SetLayer(it->second.m_managerHandle, static_cast<int32_t>(layer));
    }

    void EffekseerFeatureProcessor::SetEffectWireframe(EffectHandle handle, bool wireframe)
    {
        auto it = m_instances.find(handle);
        if (it == m_instances.end())
        {
            return;
        }

        it->second.m_wireframe = wireframe;
    }

    EffekseerFeatureProcessor::DrawGroup EffekseerFeatureProcessor::ResolveDrawGroup(
        bool visible, bool stopped, bool wireframe)
    {
        if (!visible)
        {
            return DrawGroup::None;
        }
        return wireframe && !stopped ? DrawGroup::Wireframe : DrawGroup::Normal;
    }

    EffekseerFeatureProcessor::ShaderAssetState EffekseerFeatureProcessor::NextShaderAssetState(
        ShaderAssetState from, ShaderAssetEvent event)
    {
        switch (from)
        {
        case ShaderAssetState::Unrequested:
            switch (event)
            {
            case ShaderAssetEvent::ResolveSucceeded:
                return ShaderAssetState::Requested;
            case ShaderAssetEvent::ResolveFailed:
                return ShaderAssetState::GivenUp;
            default:
                return from;
            }
        case ShaderAssetState::Requested:
            switch (event)
            {
            case ShaderAssetEvent::AssetReady:
                return ShaderAssetState::Ready;
            case ShaderAssetEvent::AssetError:
                return ShaderAssetState::GivenUp;
            default:
                return from;
            }
        case ShaderAssetState::Ready:
            return ShaderAssetState::Ready;
        case ShaderAssetState::GivenUp:
            return event == ShaderAssetEvent::Rearm ? ShaderAssetState::Unrequested : from;
        default:
            return from;
        }
    }

    void EffekseerFeatureProcessor::SetEffectCollideWithWorld(EffectHandle handle, bool collide)
    {
        auto it = m_instances.find(handle);
        if (it == m_instances.end())
        {
            return;
        }

        it->second.m_collideWithWorld = collide;
    }

    void EffekseerFeatureProcessor::ApplySceneLight(const EffekseerLightState& state)
    {
        if (m_renderer == nullptr)
        {
            return;
        }
        if (state.m_hasLight)
        {
            m_renderer->SetLightDirection(Effekseer::Vector3D(
                static_cast<float>(state.m_direction.GetX()),
                static_cast<float>(state.m_direction.GetY()),
                static_cast<float>(state.m_direction.GetZ())));
            auto toByte = [](float v)
            {
                const float clamped = v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
                return static_cast<uint8_t>(clamped * 255.0f + 0.5f);
            };
            m_renderer->SetLightColor(Effekseer::Color(
                toByte(state.m_color.GetR()), toByte(state.m_color.GetG()), toByte(state.m_color.GetB()), 255));
        }
        else
        {
            m_renderer->SetLightDirection(Effekseer::Vector3D(1.0f, 1.0f, 1.0f));
            m_renderer->SetLightColor(Effekseer::Color(255, 255, 255, 255));
        }
    }

    void EffekseerFeatureProcessor::RebuildCollisionGate()
    {
        m_collisionGate.clear();
        m_collisionGate.reserve(m_instances.size());
        for (const auto& [handle, instance] : m_instances)
        {
            m_collisionGate.push_back({ instance.m_managerHandle, instance.m_collideWithWorld });
        }
    }

    void EffekseerFeatureProcessor::SetEffectVisibleForEntity(AZ::EntityId entity, bool visible)
    {
        if (!entity.IsValid())
        {
            return;
        }
        for (auto& entry : m_instances)
        {
            if (entry.second.m_ownerEntity == entity)
            {
                entry.second.m_visible = visible;
            }
        }
    }

    void EffekseerFeatureProcessor::SetEffectRandomSeed(EffectHandle handle, AZ::s32 seed)
    {
        auto it = m_instances.find(handle);
        if (it == m_instances.end() || m_manager == nullptr)
        {
            return;
        }

        it->second.m_randomSeed = seed;
        if (seed != 0)
        {
            m_manager->SetRandomSeed(it->second.m_managerHandle, seed);
        }
        else
        {
            m_manager->SetRandomSeed(it->second.m_managerHandle, static_cast<int32_t>(AZ::Uuid::CreateRandom().GetHash()));
        }
    }

    void EffekseerFeatureProcessor::SetEffectTargetLocation(EffectHandle handle, const AZ::Vector3& location)
    {
        auto it = m_instances.find(handle);
        if (it == m_instances.end() || m_manager == nullptr)
        {
            return;
        }

        it->second.m_hasTargetLocation = true;
        it->second.m_targetLocation = location;
        m_manager->SetTargetLocation(
            it->second.m_managerHandle, Effekseer::Vector3D(location.GetX(), location.GetY(), location.GetZ()));
    }

    void EffekseerFeatureProcessor::SendEffectTrigger(EffectHandle handle, AZ::u32 index)
    {
        auto it = m_instances.find(handle);
        if (it == m_instances.end() || m_manager == nullptr)
        {
            return;
        }

        m_manager->SendTrigger(it->second.m_managerHandle, static_cast<int32_t>(index));
    }

    bool EffekseerFeatureProcessor::IsEffectAlive(EffectHandle handle)
    {
        auto it = m_instances.find(handle);
        if (it == m_instances.end())
        {
            return false;
        }

        it->second.m_lastOwnerPingTick = m_tickIndex;
        return m_manager != nullptr;
    }

    AZ::u32 EffekseerFeatureProcessor::GetActiveEffectCount() const
    {
        return static_cast<AZ::u32>(m_instances.size());
    }

    AZ::s64 EffekseerFeatureProcessor::GetEffectTermMax(const AZ::Data::Asset<EffekseerEffectAsset>& effectAsset)
    {
        Effekseer::EffectRef effect = GetOrCreateEffect(effectAsset);
        if (effect == nullptr)
        {
            return -1;
        }
        return static_cast<AZ::s64>(effect->CalculateTerm().TermMax);
    }

    void EffekseerFeatureProcessor::InvalidateEffect(const AZ::Data::AssetId& assetId)
    {
        m_effectCache.erase(assetId.m_guid);
        m_effectDistortionCache.clear();
    }

}
