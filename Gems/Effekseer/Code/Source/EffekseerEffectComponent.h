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

#include <AzCore/Asset/AssetManagerBus.h>
#include <AzCore/Component/Component.h>
#include <AzCore/Component/TickBus.h>
#include <AzFramework/Components/EditorEntityEvents.h>

namespace EffekseerGem
{
    class EffekseerFeatureProcessor;

    class EffekseerEffectComponent
        : public AZ::Component
        , protected EffekseerEffectRequestBus::Handler
        , protected AZ::Data::AssetBus::Handler
        , protected AZ::TickBus::Handler
        , public AzFramework::EditorEntityEvents
    {
    public:
        AZ_COMPONENT(EffekseerEffectComponent, EffekseerEffectComponentTypeId, AzFramework::EditorEntityEvents);

        static void Reflect(AZ::ReflectContext* context);

        static void GetProvidedServices(AZ::ComponentDescriptor::DependencyArrayType& provided);
        static void GetRequiredServices(AZ::ComponentDescriptor::DependencyArrayType& required);
        static void GetIncompatibleServices(AZ::ComponentDescriptor::DependencyArrayType& incompatible);

        EffekseerEffectComponent() = default;
        ~EffekseerEffectComponent() override = default;

        void Activate() override;
        void Deactivate() override;

        void EditorInit(AZ::EntityId entityId) override;
        void EditorActivate(AZ::EntityId entityId) override;
        void EditorDeactivate(AZ::EntityId entityId) override;

        EffectHandle PlayEffect();

        void StopEffect(bool immediately);

        bool IsEffectPlaying() const;

        AZ::Transform GetEffectTransform() const;

        const AZ::Data::Asset<EffekseerEffectAsset>& GetEffectAsset() const;

        EffectHandle GetHandle() const;

    protected:
        EffectHandle Play(const EffectPlayParams& params) override;
        void Stop(bool immediately) override;
        void Pause(bool paused) override;
        bool IsPlaying() const override;
        void SetSpeed(float speed) override;
        void SetScale(float scale) override;
        void SetColor(const AZ::Color& color) override;
        void SetLoop(bool loop) override;
        void SetEffectAsset(const AZ::Data::Asset<EffekseerEffectAsset>& asset) override;
        void SetDynamicInput(AZ::u32 index, float value) override;
        void SetDynamicInputs(const AZStd::array<float, 4>& values) override;
        void SetTargetLocation(const AZ::Vector3& location) override;
        void SetTargetEntity(AZ::EntityId targetEntity) override;
        void SendTrigger(AZ::u32 index) override;
        void SetLayer(AZ::u32 layer) override;
        void SetWireframe(bool wireframe) override;
        void SetCollideWithWorld(bool collide) override;
        void SetRandomSeed(AZ::s32 seed) override;
        EffectHandle PlayFromFrame(AZ::u32 startFrame) override;

        void OnAssetReady(AZ::Data::Asset<AZ::Data::AssetData> asset) override;
        void OnAssetReloaded(AZ::Data::Asset<AZ::Data::AssetData> asset) override;
        void OnAssetError(AZ::Data::Asset<AZ::Data::AssetData> asset) override;

        void OnTick(float deltaTime, AZ::ScriptTimePoint time) override;

        EffekseerFeatureProcessor* GetFeatureProcessor() const;

        EffectPlayParams BuildPlayParams() const;

        void StopInternal(bool immediately);
        void TryFlushPendingStop();
        void SyncTransform();

        void SyncTargetEntity();

        AZ::EntityId ResolveEntityId() const;

        void ActivateInternal();
        void DeactivateInternal();

        AZ::Crc32 OnPlayButtonClicked();
        AZ::Crc32 OnStopButtonClicked();
        AZ::Crc32 OnPauseButtonClicked();
        AZ::Crc32 OnShowFrameClicked();
        AZ::Crc32 OnStepBackClicked();
        AZ::Crc32 OnStepForwardClicked();
        AZ::Crc32 OnRerollSeedClicked();

        AZ::u32 ClampPreviewFrame(AZ::u32 frame) const;

        AZ::u32 ResolvePlayableStartFrame(AZ::u32 frame) const;

        EffectHandle ShowPreviewFrame(AZ::u32 frame);
        void StepPreviewFrame(AZ::s32 delta);
        void RerollPreviewSeed();

        bool IsEntityActive() const;

        AZ::Crc32 OnEffectAssetChanged();

        AZ::Crc32 OnAutoPlayChanged();
        AZ::Crc32 OnLoopChanged();
        AZ::Crc32 OnScaleChanged();
        AZ::Crc32 OnSpeedChanged();
        AZ::Crc32 OnColorChanged();
        AZ::Crc32 OnDynamicInputsChanged();
        AZ::Crc32 OnLayerChanged();
        AZ::Crc32 OnWireframeChanged();
        AZ::Crc32 OnCollideWithWorldChanged();
        AZ::Crc32 OnStartFrameChanged();
        AZ::Crc32 OnRandomSeedChanged();
        AZ::Crc32 OnTargetEntityChanged();
        void ApplyEffectAssetChanged();

        AZ::Data::Asset<EffekseerEffectAsset> m_effectAsset;

        bool m_autoPlay = true;

        bool m_loop = false;

        float m_scale = 1.0f;

        float m_speed = 1.0f;

        AZ::Color m_color = AZ::Color::CreateOne();

        float m_dynamicInput0 = 0.0f;
        float m_dynamicInput1 = 0.0f;
        float m_dynamicInput2 = 0.0f;
        float m_dynamicInput3 = 0.0f;
        bool m_applyDynamicInputs = false;

        AZ::u32 m_layer = 0;

        bool m_wireframe = false;

        bool m_collideWithWorld = false;

        AZ::u32 m_startFrame = 0;

        AZ::s32 m_randomSeed = 0;

        AZ::EntityId m_targetEntity;

        AZStd::vector<AZ::Data::Asset<EffekseerModelAsset>> m_externalModels;

        bool m_playButton = false;
        bool m_stopButton = false;
        bool m_pauseButton = false;
        bool m_showFrameButton = false;
        bool m_stepBackButton = false;
        bool m_stepForwardButton = false;
        bool m_rerollSeedButton = false;

        EffectHandle m_handle = InvalidEffectHandle;
        AZ::Transform m_lastTransform = AZ::Transform::CreateIdentity();
        bool m_paused = false;
        AZ::Vector3 m_lastTargetLocation = AZ::Vector3::CreateZero();
        bool m_hasLastTargetLocation = false;
        bool m_autoPlayPending = false;
        bool m_stoppedExplicitly = false;
        bool m_stopRequested = false;
        bool m_stopImmediately = false;
        mutable bool m_loggedPendingStop = false;
        bool m_playRequested = false;

        AZ::EntityId m_ownerEntityId;
        bool m_isEditorActive = false;
    };
}
