/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <EffekseerEffectComponent.h>

#include <EffekseerInternal.h>

#include <Rendering/EffekseerFeatureProcessor.h>

#include <Atom/RPI.Public/Scene.h>
#include <AzCore/Interface/Interface.h>

#include <AzCore/Asset/AssetSerializer.h>
#include <AzCore/Component/Entity.h>
#include <AzCore/Component/TransformBus.h>
#include <AzCore/RTTI/BehaviorContext.h>
#include <AzCore/Serialization/EditContext.h>
#include <AzCore/Serialization/SerializeContext.h>
#include <AzCore/Math/Uuid.h>

namespace EffekseerGem
{
    namespace
    {

        bool TransformsDiffer(const AZ::Transform& lhs, const AZ::Transform& rhs)
        {
            constexpr float positionTolerance = 1e-4f;
            constexpr float basisTolerance = 1e-4f;

            if ((lhs.GetTranslation() - rhs.GetTranslation()).GetLengthSq() > positionTolerance * positionTolerance)
            {
                return true;
            }

            for (int row = 0; row < 3; ++row)
            {
                const AZ::Vector3 lhsAxis = row == 0 ? lhs.GetBasisX() : (row == 1 ? lhs.GetBasisY() : lhs.GetBasisZ());
                const AZ::Vector3 rhsAxis = row == 0 ? rhs.GetBasisX() : (row == 1 ? rhs.GetBasisY() : rhs.GetBasisZ());
                if ((lhsAxis - rhsAxis).GetLengthSq() > basisTolerance * basisTolerance)
                {
                    return true;
                }
            }

            return false;
        }
    }

    void EffekseerEffectComponent::Reflect(AZ::ReflectContext* context)
    {
        if (AZ::SerializeContext* serializeContext = azrtti_cast<AZ::SerializeContext*>(context))
        {
            serializeContext->Class<EffekseerEffectComponent, AZ::Component>()
                ->Version(1)
                ->Field("effectAsset", &EffekseerEffectComponent::m_effectAsset)
                ->Field("autoPlay", &EffekseerEffectComponent::m_autoPlay)
                ->Field("loop", &EffekseerEffectComponent::m_loop)
                ->Field("scale", &EffekseerEffectComponent::m_scale)
                ->Field("speed", &EffekseerEffectComponent::m_speed)
                ->Field("color", &EffekseerEffectComponent::m_color)
                ->Field("startFrame", &EffekseerEffectComponent::m_startFrame)
                ->Field("randomSeed", &EffekseerEffectComponent::m_randomSeed)
                ->Field("layer", &EffekseerEffectComponent::m_layer)
                ->Field("wireframe", &EffekseerEffectComponent::m_wireframe)
                ->Field("collideWithWorld", &EffekseerEffectComponent::m_collideWithWorld)
                ->Field("applyDynamicInputs", &EffekseerEffectComponent::m_applyDynamicInputs)
                ->Field("dynamicInput0", &EffekseerEffectComponent::m_dynamicInput0)
                ->Field("dynamicInput1", &EffekseerEffectComponent::m_dynamicInput1)
                ->Field("dynamicInput2", &EffekseerEffectComponent::m_dynamicInput2)
                ->Field("dynamicInput3", &EffekseerEffectComponent::m_dynamicInput3)
                ->Field("targetEntity", &EffekseerEffectComponent::m_targetEntity)
                ->Field("externalModels", &EffekseerEffectComponent::m_externalModels)
                ->Field("playButton", &EffekseerEffectComponent::m_playButton)
                ->Field("stopButton", &EffekseerEffectComponent::m_stopButton)
                ->Field("pauseButton", &EffekseerEffectComponent::m_pauseButton)
                ->Field("showFrameButton", &EffekseerEffectComponent::m_showFrameButton)
                ->Field("stepBackButton", &EffekseerEffectComponent::m_stepBackButton)
                ->Field("stepForwardButton", &EffekseerEffectComponent::m_stepForwardButton)
                ->Field("rerollSeedButton", &EffekseerEffectComponent::m_rerollSeedButton);

            if (AZ::EditContext* editContext = serializeContext->GetEditContext())
            {
                editContext->Class<EffekseerEffectComponent>(
                    "Effekseer Effect", "Plays an Effekseer particle effect at this entity's transform")
                    ->ClassElement(AZ::Edit::ClassElements::EditorData, "")
                    ->Attribute(AZ::Edit::Attributes::Category, "Effects")
                    ->Attribute(AZ::Edit::Attributes::AppearsInAddComponentMenu, AZ_CRC_CE("Game"))
                    ->Attribute(AZ::Edit::Attributes::AutoExpand, true)
                    ->DataElement(AZ::Edit::UIHandlers::Default, &EffekseerEffectComponent::m_effectAsset,
                        "Effect", "Cooked Effekseer effect (.efkefc)")
                    ->Attribute(AZ::Edit::Attributes::ChangeNotify, &EffekseerEffectComponent::OnEffectAssetChanged)
                    ->DataElement(AZ::Edit::UIHandlers::Default, &EffekseerEffectComponent::m_autoPlay,
                        "Auto Play", "Start the effect when the component activates and whenever the asset finishes loading")
                    ->Attribute(AZ::Edit::Attributes::ChangeNotify, &EffekseerEffectComponent::OnAutoPlayChanged)
                    ->DataElement(AZ::Edit::UIHandlers::Default, &EffekseerEffectComponent::m_loop,
                        "Loop", "Restart the effect when it finishes")
                    ->Attribute(AZ::Edit::Attributes::ChangeNotify, &EffekseerEffectComponent::OnLoopChanged)
                    ->DataElement(AZ::Edit::UIHandlers::Default, &EffekseerEffectComponent::m_scale,
                        "Scale", "Uniform scale multiplier applied on top of the entity's world scale")
                    ->Attribute(AZ::Edit::Attributes::ChangeNotify, &EffekseerEffectComponent::OnScaleChanged)
                    ->Attribute(AZ::Edit::Attributes::Min, 0.001f)
                    ->Attribute(AZ::Edit::Attributes::Max, 1000.0f)
                    ->Attribute(AZ::Edit::Attributes::SoftMin, 0.01f)
                    ->Attribute(AZ::Edit::Attributes::SoftMax, 100.0f)
                    ->DataElement(AZ::Edit::UIHandlers::Default, &EffekseerEffectComponent::m_speed,
                        "Speed", "Playback speed multiplier")
                    ->Attribute(AZ::Edit::Attributes::ChangeNotify, &EffekseerEffectComponent::OnSpeedChanged)
                    ->Attribute(AZ::Edit::Attributes::Min, 0.0f)
                    ->Attribute(AZ::Edit::Attributes::Max, 100.0f)
                    ->Attribute(AZ::Edit::Attributes::SoftMax, 10.0f)
                    ->DataElement(AZ::Edit::UIHandlers::Default, &EffekseerEffectComponent::m_color,
                        "Color", "Tint multiplied into every particle of this instance")
                    ->Attribute(AZ::Edit::Attributes::ChangeNotify, &EffekseerEffectComponent::OnColorChanged)
                    ->ClassElement(AZ::Edit::ClassElements::Group, "Playback")
                    ->Attribute(AZ::Edit::Attributes::AutoExpand, false)
                    ->DataElement(AZ::Edit::UIHandlers::Default, &EffekseerEffectComponent::m_startFrame,
                        "Start Frame", "Frame (1/60 s) playback starts at. 0 plays from the beginning")
                    ->Attribute(AZ::Edit::Attributes::Min, 0)
                    ->Attribute(AZ::Edit::Attributes::ChangeNotify, &EffekseerEffectComponent::OnStartFrameChanged)
                    ->DataElement(AZ::Edit::UIHandlers::Default, &EffekseerEffectComponent::m_randomSeed,
                        "Random Seed", "Seed for this instance's randomness. 0 lets Effekseer choose each play")
                    ->Attribute(AZ::Edit::Attributes::ChangeNotify, &EffekseerEffectComponent::OnRandomSeedChanged)
                    ->DataElement(AZ::Edit::UIHandlers::Default, &EffekseerEffectComponent::m_layer,
                        "Layer", "Manager layer (0-31) that camera culling masks select")
                    ->Attribute(AZ::Edit::Attributes::Min, 0)
                    ->Attribute(AZ::Edit::Attributes::Max, 31)
                    ->Attribute(AZ::Edit::Attributes::ChangeNotify, &EffekseerEffectComponent::OnLayerChanged)
                    ->DataElement(AZ::Edit::UIHandlers::CheckBox, &EffekseerEffectComponent::m_wireframe,
                        "Wireframe",
                        "Draw this effect as wireframe - sprite, ribbon, ring, track and model nodes "
                        "alike, like the designer's wireframe view. Per component: only this emitter's "
                        "effect is outlined, every other keeps rendering normally")
                    ->Attribute(AZ::Edit::Attributes::ChangeNotify, &EffekseerEffectComponent::OnWireframeChanged)
                    ->DataElement(AZ::Edit::UIHandlers::CheckBox, &EffekseerEffectComponent::m_collideWithWorld,
                        "Collide With World",
                        "When off, this effect's particles pass through level colliders. Per component: "
                        "other emitters keep colliding. Takes effect from the next frame.")
                    ->Attribute(AZ::Edit::Attributes::ChangeNotify, &EffekseerEffectComponent::OnCollideWithWorldChanged)
                    ->ClassElement(AZ::Edit::ClassElements::Group, "Target")
                    ->Attribute(AZ::Edit::Attributes::AutoExpand, false)
                    ->DataElement(AZ::Edit::UIHandlers::Default, &EffekseerEffectComponent::m_targetEntity,
                        "Target Entity", "Entity that track nodes aim at; leave empty to use the manager default")
                    ->Attribute(AZ::Edit::Attributes::ChangeNotify, &EffekseerEffectComponent::OnTargetEntityChanged)
                    ->DataElement(AZ::Edit::UIHandlers::Default, &EffekseerEffectComponent::m_externalModels,
                        "External Models",
                        "Cooked .efkmodel assets for nodes that reference an external model, in the order the "
                        "effect's external-model indices expect")
                    ->ClassElement(AZ::Edit::ClassElements::Group, "Dynamic Inputs")
                    ->Attribute(AZ::Edit::Attributes::AutoExpand, false)
                    ->DataElement(AZ::Edit::UIHandlers::Default, &EffekseerEffectComponent::m_applyDynamicInputs,
                        "Apply Dynamic Inputs",
                        "Send the four values below to the effect's DynamicParameter inputs. Off leaves the "
                        "effect's own default inputs untouched")
                    ->Attribute(AZ::Edit::Attributes::ChangeNotify, &EffekseerEffectComponent::OnDynamicInputsChanged)
                    ->DataElement(AZ::Edit::UIHandlers::Default, &EffekseerEffectComponent::m_dynamicInput0,
                        "Input 0", "Value for dynamic input 0")
                    ->Attribute(AZ::Edit::Attributes::ChangeNotify, &EffekseerEffectComponent::OnDynamicInputsChanged)
                    ->DataElement(AZ::Edit::UIHandlers::Default, &EffekseerEffectComponent::m_dynamicInput1,
                        "Input 1", "Value for dynamic input 1")
                    ->Attribute(AZ::Edit::Attributes::ChangeNotify, &EffekseerEffectComponent::OnDynamicInputsChanged)
                    ->DataElement(AZ::Edit::UIHandlers::Default, &EffekseerEffectComponent::m_dynamicInput2,
                        "Input 2", "Value for dynamic input 2")
                    ->Attribute(AZ::Edit::Attributes::ChangeNotify, &EffekseerEffectComponent::OnDynamicInputsChanged)
                    ->DataElement(AZ::Edit::UIHandlers::Default, &EffekseerEffectComponent::m_dynamicInput3,
                        "Input 3", "Value for dynamic input 3")
                    ->Attribute(AZ::Edit::Attributes::ChangeNotify, &EffekseerEffectComponent::OnDynamicInputsChanged)
                    ->ClassElement(AZ::Edit::ClassElements::Group, "Preview")
                    ->Attribute(AZ::Edit::Attributes::AutoExpand, false)
                    ->DataElement(AZ::Edit::UIHandlers::Button, &EffekseerEffectComponent::m_playButton,
                        "Play", "Start the effect in the Editor viewport")
                    ->Attribute(AZ::Edit::Attributes::ButtonText, "Play")
                    ->Attribute(AZ::Edit::Attributes::ChangeNotify, &EffekseerEffectComponent::OnPlayButtonClicked)
                    ->DataElement(AZ::Edit::UIHandlers::Button, &EffekseerEffectComponent::m_stopButton,
                        "Stop", "Stop the effect")
                    ->Attribute(AZ::Edit::Attributes::ButtonText, "Stop")
                    ->Attribute(AZ::Edit::Attributes::ChangeNotify, &EffekseerEffectComponent::OnStopButtonClicked)
                    ->DataElement(AZ::Edit::UIHandlers::Button, &EffekseerEffectComponent::m_pauseButton,
                        "Pause", "Pause or resume the effect")
                    ->Attribute(AZ::Edit::Attributes::ButtonText, "Pause / Resume")
                    ->Attribute(AZ::Edit::Attributes::ChangeNotify, &EffekseerEffectComponent::OnPauseButtonClicked)
                    ->DataElement(AZ::Edit::UIHandlers::Button, &EffekseerEffectComponent::m_showFrameButton,
                        "Show Frame", "Restart the effect paused at the Start Frame")
                    ->Attribute(AZ::Edit::Attributes::ButtonText, "Show Frame")
                    ->Attribute(AZ::Edit::Attributes::ChangeNotify, &EffekseerEffectComponent::OnShowFrameClicked)
                    ->DataElement(AZ::Edit::UIHandlers::Button, &EffekseerEffectComponent::m_stepBackButton,
                        "Step Back", "Show the previous frame")
                    ->Attribute(AZ::Edit::Attributes::ButtonText, "Step -1")
                    ->Attribute(AZ::Edit::Attributes::ChangeNotify, &EffekseerEffectComponent::OnStepBackClicked)
                    ->DataElement(AZ::Edit::UIHandlers::Button, &EffekseerEffectComponent::m_stepForwardButton,
                        "Step Forward", "Show the next frame")
                    ->Attribute(AZ::Edit::Attributes::ButtonText, "Step +1")
                    ->Attribute(AZ::Edit::Attributes::ChangeNotify, &EffekseerEffectComponent::OnStepForwardClicked)
                    ->DataElement(AZ::Edit::UIHandlers::Button, &EffekseerEffectComponent::m_rerollSeedButton,
                        "Reroll Seed", "Restart with a fresh random seed")
                    ->Attribute(AZ::Edit::Attributes::ButtonText, "Reroll Seed")
                    ->Attribute(AZ::Edit::Attributes::ChangeNotify, &EffekseerEffectComponent::OnRerollSeedClicked);
            }
        }

        if (AZ::BehaviorContext* behaviorContext = azrtti_cast<AZ::BehaviorContext*>(context))
        {
            behaviorContext->Class<EffekseerEffectComponent>("EffekseerEffectComponent")
                ->Attribute(AZ::Script::Attributes::Category, "Effekseer")
                ->Attribute(AZ::Script::Attributes::Scope, AZ::Script::Attributes::ScopeFlags::Common)
                ->Attribute(AZ::Script::Attributes::Module, "effects")
                ->Method("PlayEffect", &EffekseerEffectComponent::PlayEffect)
                ->Method("StopEffect", &EffekseerEffectComponent::StopEffect)
                ->Method("IsEffectPlaying", &EffekseerEffectComponent::IsEffectPlaying);
        }
    }

    void EffekseerEffectComponent::GetProvidedServices(AZ::ComponentDescriptor::DependencyArrayType& provided)
    {
        provided.push_back(AZ_CRC_CE("EffekseerEffectService"));
    }

    void EffekseerEffectComponent::GetRequiredServices(AZ::ComponentDescriptor::DependencyArrayType& required)
    {
        required.push_back(AZ_CRC_CE("TransformService"));
    }

    void EffekseerEffectComponent::GetIncompatibleServices(AZ::ComponentDescriptor::DependencyArrayType& incompatible)
    {
        incompatible.push_back(AZ_CRC_CE("EffekseerEffectService"));
    }

    void EffekseerEffectComponent::Activate()
    {
        ActivateInternal();
    }

    void EffekseerEffectComponent::Deactivate()
    {
        DeactivateInternal();
    }

    void EffekseerEffectComponent::EditorInit(AZ::EntityId entityId)
    {
        m_ownerEntityId = entityId;
    }

    void EffekseerEffectComponent::EditorActivate(AZ::EntityId entityId)
    {
        m_ownerEntityId = entityId;
        m_isEditorActive = true;
        ActivateInternal();
    }

    void EffekseerEffectComponent::EditorDeactivate(AZ::EntityId entityId)
    {
        m_isEditorActive = false;
        DeactivateInternal();
        (void)entityId;
    }

    AZ::EntityId EffekseerEffectComponent::ResolveEntityId() const
    {
        if (m_ownerEntityId.IsValid())
        {
            return m_ownerEntityId;
        }

        if (GetEntity() != nullptr)
        {
            return GetEntityId();
        }

        return AZ::EntityId();
    }

    void EffekseerEffectComponent::ActivateInternal()
    {
        EffekseerEffectRequestBus::Handler::BusConnect(ResolveEntityId());
        AZ::TickBus::Handler::BusConnect();

        if (m_effectAsset.GetId().IsValid())
        {
            AZ::Data::AssetBus::Handler::BusConnect(m_effectAsset.GetId());
            if (!m_effectAsset.IsReady())
            {
                m_effectAsset.QueueLoad();
            }
        }

        m_autoPlayPending = m_autoPlay;
        m_playRequested = false;
        m_stoppedExplicitly = false;
        m_paused = false;

        if (m_handle == InvalidEffectHandle)
        {
            m_stopRequested = false;
            m_stopImmediately = false;
        }
        TryFlushPendingStop();

        if (m_autoPlay && m_effectAsset.IsReady())
        {
            PlayEffect();
        }
    }

    void EffekseerEffectComponent::DeactivateInternal()
    {
        StopInternal(true);

        AZ::Data::AssetBus::Handler::BusDisconnect();
        AZ::TickBus::Handler::BusDisconnect();
        EffekseerEffectRequestBus::Handler::BusDisconnect();
    }

    EffekseerFeatureProcessor* EffekseerEffectComponent::GetFeatureProcessor() const
    {
        const AZ::EntityId entityId = ResolveEntityId();
        if (!entityId.IsValid())
        {
            return nullptr;
        }

        return AZ::RPI::Scene::GetFeatureProcessorForEntity<EffekseerFeatureProcessor>(entityId);
    }

    AZ::Transform EffekseerEffectComponent::GetEffectTransform() const
    {
        AZ::Transform transform = AZ::Transform::CreateIdentity();
        AZ::TransformBus::EventResult(transform, ResolveEntityId(), &AZ::TransformBus::Events::GetWorldTM);
        return transform;
    }

    const AZ::Data::Asset<EffekseerEffectAsset>& EffekseerEffectComponent::GetEffectAsset() const
    {
        return m_effectAsset;
    }

    EffectHandle EffekseerEffectComponent::GetHandle() const
    {
        return m_handle;
    }

    EffectPlayParams EffekseerEffectComponent::BuildPlayParams() const
    {
        EffectPlayParams params;
        params.m_scale = m_scale;
        params.m_speed = m_speed;
        params.m_loop = m_loop;
        params.m_color = m_color;
        params.m_startFrame = ResolvePlayableStartFrame(m_startFrame);
        params.m_randomSeed = m_randomSeed;
        params.m_layer = m_layer;
        params.m_wireframe = m_wireframe;
        params.m_collideWithWorld = m_collideWithWorld;
        params.m_ownerEntity = m_ownerEntityId;
        params.m_dynamicInputs = { m_dynamicInput0, m_dynamicInput1, m_dynamicInput2, m_dynamicInput3 };
        params.m_applyDynamicInputs = m_applyDynamicInputs;
        params.m_externalModels = m_externalModels;
        return params;
    }

    EffectHandle EffekseerEffectComponent::PlayEffect()
    {
        return Play(BuildPlayParams());
    }

    EffectHandle EffekseerEffectComponent::Play(const EffectPlayParams& params)
    {
        const AZ::EntityId entityId = ResolveEntityId();
        if (!entityId.IsValid())
        {
            AZ_Warning(LogWindow, false,
                "Effekseer cannot play: the component is not attached to an entity and the Editor wrapper never "
                "reported one (EditorInit/EditorActivate were not called).");
            return InvalidEffectHandle;
        }

        if (!IsEntityActive())
        {
            return InvalidEffectHandle;
        }

        StopInternal(true);

        m_playRequested = true;

        EffekseerFeatureProcessor* featureProcessor = GetFeatureProcessor();
        if (featureProcessor == nullptr)
        {
            AZ_Warning(LogWindow, false,
                "Entity %s has an Effekseer effect but its scene has no Effekseer feature processor; the "
                "effect is not played.", entityId.ToString().c_str());
            return InvalidEffectHandle;
        }

        if (!m_effectAsset.IsReady())
        {
            if (m_effectAsset.GetId().IsValid())
            {
                AZ_TracePrintf(LogWindow, "Effect asset '%s' is still loading; playback is deferred until it is ready.\n",
                    m_effectAsset.GetHint().c_str());
                m_effectAsset.QueueLoad();
            }
            else
            {
                AZ_Warning(LogWindow, false, "Entity %s has an Effekseer effect component with no effect assigned.",
                    entityId.ToString().c_str());
            }
            return InvalidEffectHandle;
        }

        AZStd::string error;
        m_paused = false;
        m_handle = featureProcessor->PlayEffect(m_effectAsset, GetEffectTransform(), params, &error);
        if (m_handle == InvalidEffectHandle)
        {
            AZ_Error(LogWindow, false, "Failed to play effect '%s': %s", m_effectAsset.GetHint().c_str(), error.c_str());
            return InvalidEffectHandle;
        }

        m_lastTransform = GetEffectTransform();
        m_autoPlayPending = false;
        m_playRequested = false;
        m_stoppedExplicitly = false;
        if (EffekseerEditorVisibilityBridge* bridge = AZ::Interface<EffekseerEditorVisibilityBridge>::Get())
        {
            bridge->InstancePlayed(m_ownerEntityId);
        }
        return m_handle;
    }

    void EffekseerEffectComponent::StopEffect(bool immediately)
    {
        m_autoPlayPending = false;
        m_playRequested = false;
        m_stoppedExplicitly = true;
        StopInternal(immediately);
    }

    void EffekseerEffectComponent::StopInternal(bool immediately)
    {
        m_stopRequested = true;
        m_stopImmediately = m_stopImmediately || immediately;
        TryFlushPendingStop();
    }

    void EffekseerEffectComponent::TryFlushPendingStop()
    {
        if (!m_stopRequested)
        {
            return;
        }

        if (m_handle == InvalidEffectHandle)
        {
            m_stopRequested = false;
            m_stopImmediately = false;
            return;
        }

        EffekseerFeatureProcessor* featureProcessor = GetFeatureProcessor();
        if (featureProcessor == nullptr)
        {
            if (!m_loggedPendingStop)
            {
                m_loggedPendingStop = true;
                AZ_Warning(LogWindow, false,
                    "Effekseer deferred a stop for handle %d: the entity's scene has no Effekseer feature "
                    "processor right now. The stop is retried every tick.", static_cast<int>(m_handle));
            }
            return;
        }

        m_loggedPendingStop = false;

        featureProcessor->StopEffect(m_handle, m_stopImmediately);
        m_handle = InvalidEffectHandle;
        if (EffekseerEditorVisibilityBridge* bridge = AZ::Interface<EffekseerEditorVisibilityBridge>::Get())
        {
            bridge->InstanceStopped(m_ownerEntityId);
        }
        m_paused = false;
        m_stopRequested = false;
        m_stopImmediately = false;
    }

    void EffekseerEffectComponent::Stop(bool immediately)
    {
        StopEffect(immediately);
    }

    void EffekseerEffectComponent::Pause(bool paused)
    {
        if (m_handle == InvalidEffectHandle)
        {
            return;
        }

        if (EffekseerFeatureProcessor* featureProcessor = GetFeatureProcessor())
        {
            featureProcessor->PauseEffect(m_handle, paused);
        }
        m_paused = paused;
    }

    bool EffekseerEffectComponent::IsPlaying() const
    {
        return IsEffectPlaying();
    }

    bool EffekseerEffectComponent::IsEffectPlaying() const
    {
        if (m_handle == InvalidEffectHandle)
        {
            return false;
        }

        if (EffekseerFeatureProcessor* featureProcessor = GetFeatureProcessor())
        {
            return featureProcessor->IsEffectAlive(m_handle);
        }

        return false;
    }

    void EffekseerEffectComponent::SetSpeed(float speed)
    {
        m_speed = speed;
        if (m_handle != InvalidEffectHandle)
        {
            if (EffekseerFeatureProcessor* featureProcessor = GetFeatureProcessor())
            {
                featureProcessor->SetEffectSpeed(m_handle, speed);
            }
        }
    }

    void EffekseerEffectComponent::SetScale(float scale)
    {
        m_scale = scale;
        if (m_handle != InvalidEffectHandle)
        {
            if (EffekseerFeatureProcessor* featureProcessor = GetFeatureProcessor())
            {
                featureProcessor->SetEffectScale(m_handle, scale);
            }
        }
    }

    void EffekseerEffectComponent::SetColor(const AZ::Color& color)
    {
        m_color = color;
        if (m_handle != InvalidEffectHandle)
        {
            if (EffekseerFeatureProcessor* featureProcessor = GetFeatureProcessor())
            {
                featureProcessor->SetEffectColor(m_handle, color);
            }
        }
    }

    void EffekseerEffectComponent::SetLoop(bool loop)
    {
        m_loop = loop;

        if (m_handle != InvalidEffectHandle)
        {
            if (EffekseerFeatureProcessor* featureProcessor = GetFeatureProcessor())
            {
                if (featureProcessor->IsEffectAlive(m_handle))
                {
                    featureProcessor->SetEffectLoop(m_handle, loop);
                }
                else
                {
                    m_handle = InvalidEffectHandle;
                }
            }
        }

        if (loop && m_handle == InvalidEffectHandle && IsEntityActive() && m_effectAsset.IsReady())
        {
            PlayEffect();
        }
    }

    void EffekseerEffectComponent::SetEffectAsset(const AZ::Data::Asset<EffekseerEffectAsset>& asset)
    {
        if (asset.GetId() == m_effectAsset.GetId())
        {
            return;
        }

        m_effectAsset = asset;
        ApplyEffectAssetChanged();
    }

    void EffekseerEffectComponent::SetDynamicInput(AZ::u32 index, float value)
    {
        constexpr AZ::u32 DynamicInputCount = 4;
        if (index >= DynamicInputCount)
        {
            AZ_Warning(LogWindow, false,
                "Effekseer dynamic input index %u is out of range (the runtime supports 0-%u); ignored.",
                index, DynamicInputCount - 1);
            return;
        }

        float* const slots[DynamicInputCount] = {
            &m_dynamicInput0, &m_dynamicInput1, &m_dynamicInput2, &m_dynamicInput3
        };
        *slots[index] = value;
        m_applyDynamicInputs = true;

        if (m_handle != InvalidEffectHandle)
        {
            if (EffekseerFeatureProcessor* featureProcessor = GetFeatureProcessor())
            {
                featureProcessor->SetEffectDynamicInput(m_handle, index, value);
            }
        }
    }

    void EffekseerEffectComponent::SetDynamicInputs(const AZStd::array<float, 4>& values)
    {
        m_dynamicInput0 = values[0];
        m_dynamicInput1 = values[1];
        m_dynamicInput2 = values[2];
        m_dynamicInput3 = values[3];
        m_applyDynamicInputs = true;

        if (m_handle != InvalidEffectHandle)
        {
            if (EffekseerFeatureProcessor* featureProcessor = GetFeatureProcessor())
            {
                for (AZ::u32 index = 0; index < static_cast<AZ::u32>(values.size()); ++index)
                {
                    featureProcessor->SetEffectDynamicInput(m_handle, index, values[index]);
                }
            }
        }
    }

    void EffekseerEffectComponent::SetTargetLocation(const AZ::Vector3& location)
    {
        m_targetEntity = AZ::EntityId();
        m_lastTargetLocation = location;
        m_hasLastTargetLocation = true;

        if (m_handle != InvalidEffectHandle)
        {
            if (EffekseerFeatureProcessor* featureProcessor = GetFeatureProcessor())
            {
                featureProcessor->SetEffectTargetLocation(m_handle, location);
            }
        }
    }

    void EffekseerEffectComponent::SetTargetEntity(AZ::EntityId targetEntity)
    {
        m_targetEntity = targetEntity;
        m_hasLastTargetLocation = false;

        if (targetEntity.IsValid())
        {
            SyncTargetEntity();
        }
    }

    void EffekseerEffectComponent::SendTrigger(AZ::u32 index)
    {
        if (m_handle == InvalidEffectHandle)
        {
            AZ_Warning(LogWindow, false,
                "Effekseer trigger %u was requested while no instance is playing; the trigger is dropped.", index);
            return;
        }

        if (EffekseerFeatureProcessor* featureProcessor = GetFeatureProcessor())
        {
            featureProcessor->SendEffectTrigger(m_handle, index);
        }
    }

    void EffekseerEffectComponent::SetLayer(AZ::u32 layer)
    {
        if (layer > 31)
        {
            AZ_Warning(LogWindow, false, "Effekseer layer %u is out of range (0-31); clamped.", layer);
            layer = 31;
        }

        m_layer = layer;
        if (m_handle != InvalidEffectHandle)
        {
            if (EffekseerFeatureProcessor* featureProcessor = GetFeatureProcessor())
            {
                featureProcessor->SetEffectLayer(m_handle, layer);
            }
        }
    }

    void EffekseerEffectComponent::SetWireframe(bool wireframe)
    {
        m_wireframe = wireframe;
        if (m_handle != InvalidEffectHandle)
        {
            if (EffekseerFeatureProcessor* featureProcessor = GetFeatureProcessor())
            {
                featureProcessor->SetEffectWireframe(m_handle, wireframe);
            }
        }
    }

    void EffekseerEffectComponent::SetCollideWithWorld(bool collide)
    {
        m_collideWithWorld = collide;
        if (m_handle != InvalidEffectHandle)
        {
            if (EffekseerFeatureProcessor* featureProcessor = GetFeatureProcessor())
            {
                featureProcessor->SetEffectCollideWithWorld(m_handle, collide);
            }
        }
    }

    void EffekseerEffectComponent::SetRandomSeed(AZ::s32 seed)
    {
        m_randomSeed = seed;
        if (m_handle != InvalidEffectHandle)
        {
            if (EffekseerFeatureProcessor* featureProcessor = GetFeatureProcessor())
            {
                featureProcessor->SetEffectRandomSeed(m_handle, seed);
            }
        }
    }

    EffectHandle EffekseerEffectComponent::PlayFromFrame(AZ::u32 startFrame)
    {
        EffectPlayParams params = BuildPlayParams();
        params.m_startFrame = startFrame;
        return Play(params);
    }

    AZ::Crc32 EffekseerEffectComponent::OnEffectAssetChanged()
    {
        ApplyEffectAssetChanged();
        return AZ::Edit::PropertyRefreshLevels::AttributesAndValues;
    }

    void EffekseerEffectComponent::ApplyEffectAssetChanged()
    {
        StopInternal(true);
        m_stoppedExplicitly = false;
        AZ::Data::AssetBus::Handler::BusDisconnect();

        if (m_effectAsset.GetId().IsValid())
        {
            AZ::Data::AssetBus::Handler::BusConnect(m_effectAsset.GetId());
            if (!m_effectAsset.IsReady())
            {
                m_effectAsset.QueueLoad();
            }
        }
    }

    void EffekseerEffectComponent::OnAssetReady(AZ::Data::Asset<AZ::Data::AssetData> asset)
    {
        if (asset.GetId() != m_effectAsset.GetId())
        {
            return;
        }

        m_effectAsset = AZ::Data::Asset<EffekseerEffectAsset>(asset);
        m_startFrame = ResolvePlayableStartFrame(m_startFrame);
        if ((m_autoPlay || m_playRequested) && !m_stoppedExplicitly)
        {
            PlayEffect();
        }
    }

    void EffekseerEffectComponent::OnAssetReloaded(AZ::Data::Asset<AZ::Data::AssetData> asset)
    {
        if (asset.GetId() != m_effectAsset.GetId())
        {
            return;
        }

        if (EffekseerFeatureProcessor* featureProcessor = GetFeatureProcessor())
        {
            featureProcessor->InvalidateEffect(asset.GetId());
        }

        const bool wasPlaying = m_handle != InvalidEffectHandle;
        const bool wasPaused = m_paused;
        StopInternal(true);
        m_effectAsset = AZ::Data::Asset<EffekseerEffectAsset>(asset);
        m_startFrame = ResolvePlayableStartFrame(m_startFrame);

        AZ_TracePrintf(LogWindow, "Effect '%s' was re-cooked; restarting it from the new data.\n",
            m_effectAsset.GetHint().c_str());

        if (wasPlaying || ((m_autoPlay || m_playRequested) && !m_stoppedExplicitly))
        {
            if (PlayEffect() != InvalidEffectHandle && wasPaused)
            {
                Pause(true);
            }
        }
    }

    void EffekseerEffectComponent::OnAssetError(AZ::Data::Asset<AZ::Data::AssetData> asset)
    {
        if (asset.GetId() != m_effectAsset.GetId())
        {
            return;
        }

        StopInternal(true);

        AZ_Error(LogWindow, false,
            "Effekseer effect asset '%s' (%s) failed to load. Check that the .efkefc/.efk is a valid "
            "compiled effect and that the Asset Processor job succeeded. If the file was just added, "
            "wait for its 'Effekseer Effect' job to finish and try again.",
            m_effectAsset.GetHint().c_str(), m_effectAsset.GetId().ToString<AZStd::string>().c_str());
    }

    void EffekseerEffectComponent::SyncTransform()
    {
        if (m_handle == InvalidEffectHandle)
        {
            return;
        }

        EffekseerFeatureProcessor* featureProcessor = GetFeatureProcessor();
        if (featureProcessor == nullptr)
        {
            return;
        }

        const AZ::Transform worldTransform = GetEffectTransform();
        if (TransformsDiffer(worldTransform, m_lastTransform))
        {
            featureProcessor->SetEffectTransform(m_handle, worldTransform);
            m_lastTransform = worldTransform;
        }
    }

    void EffekseerEffectComponent::SyncTargetEntity()
    {
        if (!m_targetEntity.IsValid() || m_handle == InvalidEffectHandle)
        {
            return;
        }

        AZ::Transform targetTransform = AZ::Transform::CreateIdentity();
        AZ::TransformBus::EventResult(targetTransform, m_targetEntity, &AZ::TransformBus::Events::GetWorldTM);
        const AZ::Vector3 targetPosition = targetTransform.GetTranslation();

        if (m_hasLastTargetLocation && targetPosition.IsClose(m_lastTargetLocation, 1e-4f))
        {
            return;
        }

        m_lastTargetLocation = targetPosition;
        m_hasLastTargetLocation = true;
        if (EffekseerFeatureProcessor* featureProcessor = GetFeatureProcessor())
        {
            featureProcessor->SetEffectTargetLocation(m_handle, targetPosition);
        }
    }

    void EffekseerEffectComponent::OnTick(float, AZ::ScriptTimePoint)
    {
        TryFlushPendingStop();

        if (!m_effectAsset.GetId().IsValid() && m_handle != InvalidEffectHandle)
        {
            AZ_TracePrintf(LogWindow, "Effekseer effect asset was cleared; stopping the running instance.\n");
            StopInternal(true);
        }

        if (m_handle == InvalidEffectHandle)
        {
            if ((m_autoPlayPending || m_playRequested) && m_effectAsset.IsReady() && GetFeatureProcessor() != nullptr)
            {
                m_autoPlayPending = false;
                if (PlayEffect() == InvalidEffectHandle)
                {
                    m_playRequested = false;
                }
            }
            return;
        }

        EffekseerFeatureProcessor* featureProcessor = GetFeatureProcessor();
        if (featureProcessor == nullptr)
        {
            return;
        }

        if (!featureProcessor->IsEffectAlive(m_handle))
        {
            const EffectHandle finishedHandle = m_handle;
            m_handle = InvalidEffectHandle;
            m_paused = false;
            m_hasLastTargetLocation = false;

            if (const AZ::EntityId entityId = ResolveEntityId(); entityId.IsValid())
            {
                EffekseerEffectNotificationBus::Event(
                    entityId, &EffekseerEffectNotifications::OnEffectFinished, finishedHandle);
            }
            return;
        }

        SyncTransform();
        SyncTargetEntity();
    }

    AZ::Crc32 EffekseerEffectComponent::OnAutoPlayChanged()
    {
        if (m_autoPlay)
        {
            m_autoPlayPending = true;
            if (m_handle == InvalidEffectHandle)
            {
                m_stoppedExplicitly = false;
                if (m_effectAsset.IsReady())
                {
                    PlayEffect();
                }
                else if (m_effectAsset.GetId().IsValid())
                {
                    m_effectAsset.QueueLoad();
                }
            }
        }
        else
        {
            StopEffect(true);
        }
        return AZ::Edit::PropertyRefreshLevels::AttributesAndValues;
    }

    AZ::Crc32 EffekseerEffectComponent::OnLoopChanged()
    {
        SetLoop(m_loop);
        return AZ::Edit::PropertyRefreshLevels::AttributesAndValues;
    }

    AZ::Crc32 EffekseerEffectComponent::OnScaleChanged()
    {
        SetScale(m_scale);
        return AZ::Edit::PropertyRefreshLevels::AttributesAndValues;
    }

    AZ::Crc32 EffekseerEffectComponent::OnSpeedChanged()
    {
        SetSpeed(m_speed);
        return AZ::Edit::PropertyRefreshLevels::AttributesAndValues;
    }

    AZ::Crc32 EffekseerEffectComponent::OnColorChanged()
    {
        SetColor(m_color);
        return AZ::Edit::PropertyRefreshLevels::AttributesAndValues;
    }

    AZ::Crc32 EffekseerEffectComponent::OnDynamicInputsChanged()
    {

        if (m_applyDynamicInputs && m_handle != InvalidEffectHandle)
        {
            SetDynamicInputs({ m_dynamicInput0, m_dynamicInput1, m_dynamicInput2, m_dynamicInput3 });
        }
        return AZ::Edit::PropertyRefreshLevels::AttributesAndValues;
    }

    AZ::Crc32 EffekseerEffectComponent::OnLayerChanged()
    {
        SetLayer(m_layer);
        return AZ::Edit::PropertyRefreshLevels::AttributesAndValues;
    }

    AZ::Crc32 EffekseerEffectComponent::OnWireframeChanged()
    {
        SetWireframe(m_wireframe);
        return AZ::Edit::PropertyRefreshLevels::AttributesAndValues;
    }

    AZ::Crc32 EffekseerEffectComponent::OnCollideWithWorldChanged()
    {
        SetCollideWithWorld(m_collideWithWorld);
        return AZ::Edit::PropertyRefreshLevels::AttributesAndValues;
    }

    AZ::Crc32 EffekseerEffectComponent::OnStartFrameChanged()
    {
        m_startFrame = ClampPreviewFrame(m_startFrame);
        return AZ::Edit::PropertyRefreshLevels::AttributesAndValues;
    }

    AZ::Crc32 EffekseerEffectComponent::OnRandomSeedChanged()
    {
        SetRandomSeed(m_randomSeed);
        return AZ::Edit::PropertyRefreshLevels::AttributesAndValues;
    }

    AZ::Crc32 EffekseerEffectComponent::OnTargetEntityChanged()
    {
        SetTargetEntity(m_targetEntity);
        return AZ::Edit::PropertyRefreshLevels::AttributesAndValues;
    }

    bool EffekseerEffectComponent::IsEntityActive() const
    {
        if (m_isEditorActive)
        {
            return true;
        }

        const AZ::Entity* entity = GetEntity();
        return entity != nullptr &&
            (entity->GetState() == AZ::Entity::State::Active ||
             entity->GetState() == AZ::Entity::State::Activating);
    }

    AZ::Crc32 EffekseerEffectComponent::OnPlayButtonClicked()
    {
        if (IsEntityActive())
        {
            PlayEffect();
        }
        else
        {
            AZ_Warning(LogWindow, false,
                "Effekseer 'Play' was clicked on a component that is not active in the Editor (entity %s). "
                "The preview buttons only drive edit-mode playback while the entity is active; they do nothing "
                "during game mode.", ResolveEntityId().ToString().c_str());
        }
        return AZ::Edit::PropertyRefreshLevels::AttributesAndValues;
    }

    AZ::Crc32 EffekseerEffectComponent::OnStopButtonClicked()
    {
        if (IsEntityActive())
        {
            StopEffect(true);
        }
        return AZ::Edit::PropertyRefreshLevels::AttributesAndValues;
    }

    AZ::Crc32 EffekseerEffectComponent::OnPauseButtonClicked()
    {
        if (IsEntityActive())
        {
            Pause(!m_paused);
        }
        return AZ::Edit::PropertyRefreshLevels::AttributesAndValues;
    }

    AZ::u32 EffekseerEffectComponent::ClampPreviewFrame(AZ::u32 frame) const
    {
        if (EffekseerFeatureProcessor* featureProcessor = GetFeatureProcessor())
        {
            const AZ::s64 termMax = featureProcessor->GetEffectTermMax(m_effectAsset);
            if (termMax >= 0 && static_cast<AZ::s64>(frame) >= termMax)
            {
                return termMax > 0 ? static_cast<AZ::u32>(termMax - 1) : 0;
            }
        }
        return frame;
    }

    AZ::u32 EffekseerEffectComponent::ResolvePlayableStartFrame(AZ::u32 frame) const
    {
        if (EffekseerFeatureProcessor* featureProcessor = GetFeatureProcessor())
        {
            const AZ::s64 termMax = featureProcessor->GetEffectTermMax(m_effectAsset);
            if (termMax >= 0 && static_cast<AZ::s64>(frame) >= termMax)
            {
                return 0;
            }
        }
        return frame;
    }

    EffectHandle EffekseerEffectComponent::ShowPreviewFrame(AZ::u32 frame)
    {
        if (!IsEntityActive())
        {
            return InvalidEffectHandle;
        }

        m_startFrame = ClampPreviewFrame(frame);

        EffectPlayParams params = BuildPlayParams();
        params.m_startFrame = m_startFrame;
        const EffectHandle handle = Play(params);
        if (handle != InvalidEffectHandle)
        {
            Pause(true);
        }
        return handle;
    }

    void EffekseerEffectComponent::StepPreviewFrame(AZ::s32 delta)
    {
        if (!IsEntityActive())
        {
            return;
        }

        AZ::s32 next = static_cast<AZ::s32>(m_startFrame) + delta;
        if (next < 0)
        {
            next = 0;
        }
        ShowPreviewFrame(static_cast<AZ::u32>(next));
    }

    void EffekseerEffectComponent::RerollPreviewSeed()
    {
        if (!IsEntityActive())
        {
            return;
        }

        const bool wasPaused = m_paused;
        m_randomSeed = static_cast<AZ::s32>(AZ::Uuid::CreateRandom().GetHash());
        if (m_randomSeed == 0)
        {
            m_randomSeed = 1;
        }

        const EffectHandle handle = Play(BuildPlayParams());
        if (handle != InvalidEffectHandle && wasPaused)
        {
            Pause(true);
        }
    }

    AZ::Crc32 EffekseerEffectComponent::OnShowFrameClicked()
    {
        ShowPreviewFrame(m_startFrame);
        return AZ::Edit::PropertyRefreshLevels::AttributesAndValues;
    }

    AZ::Crc32 EffekseerEffectComponent::OnStepBackClicked()
    {
        StepPreviewFrame(-1);
        return AZ::Edit::PropertyRefreshLevels::AttributesAndValues;
    }

    AZ::Crc32 EffekseerEffectComponent::OnStepForwardClicked()
    {
        StepPreviewFrame(1);
        return AZ::Edit::PropertyRefreshLevels::AttributesAndValues;
    }

    AZ::Crc32 EffekseerEffectComponent::OnRerollSeedClicked()
    {
        RerollPreviewSeed();
        return AZ::Edit::PropertyRefreshLevels::AttributesAndValues;
    }
}
