/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#pragma once

#include <Effekseer/EffekseerBus.h>
#include <Effekseer/EffekseerEffectAsset.h>
#include <Effekseer/EffekseerTypeIds.h>

#include <Physics/EffekseerPhysicsCollision.h>
#include <Runtime/EffekseerPlaybackTime.h>
#include <Runtime/EffekseerSceneLighting.h>

#include <AzCore/Asset/AssetCommon.h>
#include <AzCore/Component/TickBus.h>
#include <AzCore/std/containers/array.h>
#include <AzCore/std/containers/unordered_map.h>
#include <AzCore/std/smart_ptr/unique_ptr.h>

#include <Atom/RPI.Public/DynamicDraw/DynamicDrawContext.h>
#include <Atom/RPI.Public/FeatureProcessor.h>
#include <Atom/RPI.Public/Pass/Pass.h>
#include <Atom/RHI/Base.h>
#include <Atom/RPI.Public/Shader/Shader.h>
#include <Atom/RPI.Reflect/Shader/ShaderAsset.h>

#include <EffekseerRendererCommon/EffekseerRenderer.Renderer.h>

#include <Effekseer.h>
#include <Effekseer/Network/Effekseer.Server.h>

namespace EffekseerGem
{
    class AtomTextureLoader;
    class AtomModelLoader;
    class AtomCurveLoader;
    class AtomMaterialLoader;
    class AtomSoundLoader;
    class MiniAudioSoundPlayer;
    class EffekseerEffectComponent;

    namespace Rendering
    {
        class AtomRenderer;
    }

    int32_t ResolvePlayStartFrame(const Effekseer::EffectRef& effect, AZ::u32 startFrame);

    class EffekseerFeatureProcessor final
        : public AZ::RPI::FeatureProcessor
        , private AZ::TickBus::Handler
        , private AZ::Data::AssetBus::MultiHandler
    {
    public:
        AZ_RTTI(EffekseerFeatureProcessor, EffekseerFeatureProcessorTypeId, AZ::RPI::FeatureProcessor);
        AZ_CLASS_ALLOCATOR(EffekseerFeatureProcessor, AZ::SystemAllocator);

        static void Reflect(AZ::ReflectContext* context);

        static constexpr const char* PassName = "EffekseerPass";
        static constexpr const char* PassRequestPath = "Passes/EffekseerPassRequest.azasset";
        static constexpr const char* PrepassName = "EffekseerPrepass";
        static constexpr const char* PrepassRequestPath = "Passes/EffekseerPrepassRequest.azasset";
        static constexpr const char* BackgroundCopyPassName = "EffekseerBackgroundCopy";
        static constexpr const char* BackgroundCopyPassRequestPath = "Passes/EffekseerBackgroundCopyRequest.azasset";
        static constexpr const char* BackgroundAttachmentName = "EffekseerBackground";
        static constexpr const char* GpuComputePassName = "EffekseerGpuComputePass";
        static constexpr const char* ShaderPath = "Shaders/Effekseer/EffekseerParticle.azshader";
        static constexpr const char* ModelShaderPath = "Shaders/Effekseer/EffekseerModel.azshader";
        static constexpr const char* AnchorPassName = "TransparentPass";

        EffekseerFeatureProcessor();
        ~EffekseerFeatureProcessor() override;

        void Activate() override;
        void Deactivate() override;
        void AddRenderPasses(AZ::RPI::RenderPipeline* pipeline) override;
        void OnBeginPrepareRender() override;
        void OnRenderPipelineRemoved(AZ::RPI::RenderPipeline* pipeline) override;

        EffectHandle PlayEffect(
            const AZ::Data::Asset<EffekseerEffectAsset>& effectAsset,
            const AZ::Transform& transform,
            const EffectPlayParams& params,
            AZStd::string* outError = nullptr);

        void StopEffect(EffectHandle handle, bool immediately);

        void PauseEffect(EffectHandle handle, bool paused);
        void SetEffectTransform(EffectHandle handle, const AZ::Transform& transform);
        void SetEffectColor(EffectHandle handle, const AZ::Color& color);
        void SetEffectSpeed(EffectHandle handle, float speed);
        void SetEffectScale(EffectHandle handle, float scale);
        void SetEffectLoop(EffectHandle handle, bool loop);
        void SetEffectDynamicInput(EffectHandle handle, AZ::u32 index, float value);
        void SetEffectLayer(EffectHandle handle, AZ::u32 layer);
        void SetEffectWireframe(EffectHandle handle, bool wireframe);

        enum class DrawGroup
        {
            None,
            Normal,
            Wireframe,
        };
        static DrawGroup ResolveDrawGroup(bool visible, bool stopped, bool wireframe);

        enum class ShaderAssetState
        {
            Unrequested,
            Requested,
            Ready,
            GivenUp,
        };
        enum class ShaderAssetEvent
        {
            ResolveFailed,
            ResolveSucceeded,
            AssetReady,
            AssetError,
            Rearm,
        };
        static ShaderAssetState NextShaderAssetState(ShaderAssetState from, ShaderAssetEvent event);
        void SetEffectCollideWithWorld(EffectHandle handle, bool collide);
        void SetEffectVisibleForEntity(AZ::EntityId entity, bool visible);
        void SetEffectRandomSeed(EffectHandle handle, AZ::s32 seed);
        void SetEffectTargetLocation(EffectHandle handle, const AZ::Vector3& location);
        void SendEffectTrigger(EffectHandle handle, AZ::u32 index);

        bool IsEffectAlive(EffectHandle handle);
        AZ::u32 GetActiveEffectCount() const;

        AZ::s64 GetEffectTermMax(const AZ::Data::Asset<EffekseerEffectAsset>& effectAsset);

        void InvalidateEffect(const AZ::Data::AssetId& assetId);

    private:
        struct EffectInstance
        {
            Effekseer::EffectRef m_effect;
            Effekseer::Handle m_managerHandle = -1;
            AZ::Transform m_transform = AZ::Transform::CreateIdentity();
            AZ::Color m_color = AZ::Color::CreateOne();
            float m_scale = 1.0f;
            float m_speed = 1.0f;
            bool m_loop = false;
            bool m_paused = false;
            bool m_designerLoop = false;
            AZ::s32 m_loopStartFrame = 0;
            AZ::s32 m_loopEndFrame = -1;
            double m_loopElapsedSeconds = 0.0;
            bool m_loggedLoopRestart = false;
            EffekseerInstancePlaybackTime m_playback;
            AZ::s32 m_randomSeed = 0;
            AZStd::array<float, 4> m_dynamicInputs = { 0.0f, 0.0f, 0.0f, 0.0f };
            bool m_applyDynamicInputs = false;
            AZ::u32 m_layer = 0;
            bool m_wireframe = false;
            bool m_collideWithWorld = true;
            bool m_visible = true;
            AZ::EntityId m_ownerEntity;
            bool m_hasTargetLocation = false;
            AZ::Vector3 m_targetLocation = AZ::Vector3::CreateZero();
            AZStd::vector<Effekseer::ModelRef> m_externalModels;
            bool m_stopped = false;
            AZ::u64 m_stoppedSinceTick = 0;
            AZ::u64 m_lastOwnerPingTick = 0;
        };

        struct PassEntry
        {
            AZ::RPI::RenderPipeline* m_pipeline = nullptr;
            const char* m_passName = PassName;
            bool m_isPrepass = false;
            AZ::RPI::Ptr<AZ::RPI::RasterPass> m_pass;
            AZ::RHI::Ptr<AZ::RPI::DynamicDrawContext> m_drawContext;
            AZ::RHI::Ptr<AZ::RPI::DynamicDrawContext> m_modelDrawContext;
            AZStd::unordered_map<const AZ::RPI::Shader*, AZ::RHI::Ptr<AZ::RPI::DynamicDrawContext>> m_materialDrawContexts;
            AZ::RPI::Ptr<AZ::RPI::PassAttachment> m_backgroundAttachment;
            Effekseer::Backend::TextureRef m_backgroundTexture;
            const AZ::RHI::ImageView* m_backgroundImageView = nullptr;
            AZ::RPI::Ptr<AZ::RPI::Pass> m_copyPass;
            AZ::RPI::Ptr<AZ::RPI::Pass> m_gpuComputePass;
            bool m_drewOnce = false;
        };

        struct ShaderSlot
        {
            AZStd::string_view m_productPath;
            AZ::Data::Asset<AZ::RPI::ShaderAsset> m_asset;
            AZ::Data::Instance<AZ::RPI::Shader> m_shader;
            ShaderAssetState m_state = ShaderAssetState::Unrequested;
        };

        void OnTick(float deltaTime, AZ::ScriptTimePoint time) override;

        void RebuildCollisionGate();

        void ApplySceneLight(const EffekseerLightState& state);

        bool InitializeRuntime();
        void ShutdownRuntime();
        void TrackPass(AZ::RPI::RenderPipeline* pipeline);
        AZ::RHI::Ptr<AZ::RPI::DynamicDrawContext> CreatePassDrawContext(
            const AZ::Data::Instance<AZ::RPI::Shader>& shader,
            AZStd::vector<AZ::RPI::DynamicDrawContext::VertexChannel> vertexChannels,
            AZ::RPI::RasterPass* pass,
            const char* contextName);
        void EnsureDrawContext(PassEntry& entry);
        void EnsureModelDrawContext(PassEntry& entry);
        bool UpdateBackground(PassEntry& entry);
        void UpdateSceneDepth(PassEntry& entry, const AZ::RPI::ViewPtr& view, bool depthIsReversed);
        AZ::RPI::DynamicDrawContext* GetOrCreateMaterialDrawContext(const AZ::Data::Instance<AZ::RPI::Shader>& shader);
        bool EnsureShader();
        bool EnsureModelShader();
        void RequestShaderAsset(ShaderSlot& slot);
        void RearmShaderRequests();
        ShaderSlot* FindSlotForAssetId(const AZ::Data::AssetId& assetId);

        void OnAssetReady(AZ::Data::Asset<AZ::Data::AssetData> asset) override;
        void OnAssetError(AZ::Data::Asset<AZ::Data::AssetData> asset) override;
        void ApplyTransform(EffectInstance& instance) const;
        void ApplyInstanceParameters(EffectInstance& instance);
        bool RestartInstance(EffectInstance& instance);
        Effekseer::EffectRef GetOrCreateEffect(const AZ::Data::Asset<EffekseerEffectAsset>& effectAsset);
        bool BuildExternalModels(
            const EffectPlayParams& params, AZStd::vector<Effekseer::ModelRef>& outModels);

        static constexpr int32_t MaxInstances = 10000;

        Effekseer::ManagerRef m_manager;
        Effekseer::TextureLoaderRef m_textureLoader;
        AtomTextureLoader* m_atomTextureLoader = nullptr;
        Effekseer::ModelLoaderRef m_modelLoader;
        AtomModelLoader* m_atomModelLoader = nullptr;
        Effekseer::CurveLoaderRef m_curveLoader;
        AtomCurveLoader* m_atomCurveLoader = nullptr;
        Effekseer::MaterialLoaderRef m_materialLoader;
        AtomMaterialLoader* m_atomMaterialLoader = nullptr;
        Effekseer::SoundLoaderRef m_soundLoader;
        AtomSoundLoader* m_atomSoundLoader = nullptr;
        Effekseer::SoundPlayerRef m_soundPlayer;
        Effekseer::ServerRef m_liveLinkServer;
        EffekseerRenderer::RendererRef m_rendererRef;
        Rendering::AtomRenderer* m_renderer = nullptr;
        Effekseer::Backend::TextureRef m_depthGateTexture;
        EffekseerLightState m_lightState;
        bool m_lightStateValid = false;

        ShaderSlot m_particleShaderSlot{ ShaderPath };
        ShaderSlot m_modelShaderSlot{ ModelShaderPath };

        AZStd::vector<PassEntry> m_passEntries;
        PassEntry* m_drawingEntry = nullptr;
        AZStd::unordered_map<EffectHandle, EffectInstance> m_instances;
        AZStd::vector<CollisionGateEntry> m_collisionGate;
        AZStd::unordered_map<AZ::Uuid, Effekseer::ModelRef> m_externalModelCache;
        AZStd::unordered_map<AZ::Uuid, Effekseer::EffectRef> m_effectCache;
        AZStd::unordered_map<const Effekseer::Effect*, bool> m_effectDistortionCache;
        EffectHandle m_nextHandle = 1;
        AZ::u64 m_tickIndex = 0;
        double m_rendererTime = 0.0;
        static constexpr AZ::u64 OrphanPingTicks = 60;
        static constexpr AZ::u64 StoppedGraceTicks = 180;

        bool m_runtimeInitialized = false;
        bool m_tickConnected = false;
        bool m_loggedBeginRenderingFailure = false;
        bool m_loggedNoPass = false;
        bool m_loggedMissingBackground = false;
    };
}
