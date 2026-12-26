/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#pragma once

#include <AzCore/Asset/AssetCommon.h>
#include <AzCore/Math/Color.h>
#include <AzCore/Component/EntityId.h>
#include <AzCore/EBus/EBus.h>
#include <AzCore/Math/Transform.h>
#include <AzCore/Math/Vector3.h>
#include <AzCore/std/containers/array.h>
#include <AzCore/std/string/string.h>

#include <Effekseer/EffekseerEffectAsset.h>
#include <Effekseer/EffekseerModelAsset.h>
#include <Effekseer/EffekseerTypeIds.h>

#include <AzCore/std/containers/vector.h>

namespace EffekseerGem
{
    using EffectHandle = AZ::u32;

    inline constexpr EffectHandle InvalidEffectHandle = 0;

    struct EffectPlayParams
    {
        AZ_TYPE_INFO(EffectPlayParams, EffekseerPlayParamsTypeId);

        float m_scale = 1.0f;

        float m_speed = 1.0f;

        bool m_loop = false;

        AZ::Color m_color = AZ::Color::CreateOne();

        AZ::u32 m_startFrame = 0;

        AZ::s32 m_randomSeed = 0;

        AZStd::array<float, 4> m_dynamicInputs = { 0.0f, 0.0f, 0.0f, 0.0f };

        bool m_applyDynamicInputs = false;

        bool m_hasTargetLocation = false;
        AZ::Vector3 m_targetLocation = AZ::Vector3::CreateZero();

        AZ::u32 m_layer = 0;

        bool m_wireframe = false;

        bool m_collideWithWorld = false;

        AZ::EntityId m_ownerEntity;

        AZStd::vector<AZ::Data::Asset<EffekseerModelAsset>> m_externalModels;
    };

    class EffekseerEditorVisibilityBridge
    {
    public:
        AZ_RTTI(EffekseerEditorVisibilityBridge, "{EB8FBCA0-0F68-42BD-8175-E0CA8F2ED29C}");
    public:
        virtual ~EffekseerEditorVisibilityBridge() = default;
        virtual void InstancePlayed(AZ::EntityId entity) = 0;
        virtual void InstanceStopped(AZ::EntityId entity) = 0;
    };

    class EffekseerEffectRequests
        : public AZ::EBusTraits
    {
    public:
        using BusIdType = AZ::EntityId;
        static const AZ::EBusAddressPolicy AddressPolicy = AZ::EBusAddressPolicy::ById;
        static const AZ::EBusHandlerPolicy HandlerPolicy = AZ::EBusHandlerPolicy::Single;

        AZ_RTTI(EffekseerEffectRequests, EffekseerEffectRequestsTypeId);
        virtual ~EffekseerEffectRequests() = default;

        virtual EffectHandle Play(const EffectPlayParams& params) = 0;

        virtual void Stop(bool immediately) = 0;

        virtual void Pause(bool paused) = 0;

        virtual bool IsPlaying() const = 0;

        virtual void SetSpeed(float speed) = 0;

        virtual void SetScale(float scale) = 0;

        virtual void SetColor(const AZ::Color& color) = 0;

        virtual void SetLoop(bool loop) = 0;

        virtual void SetEffectAsset(const AZ::Data::Asset<EffekseerEffectAsset>& asset) = 0;

        virtual void SetDynamicInput(AZ::u32 index, float value) = 0;

        virtual void SetDynamicInputs(const AZStd::array<float, 4>& values) = 0;

        virtual void SetTargetLocation(const AZ::Vector3& location) = 0;

        virtual void SetTargetEntity(AZ::EntityId targetEntity) = 0;

        virtual void SendTrigger(AZ::u32 index) = 0;

        virtual void SetLayer(AZ::u32 layer) = 0;

        virtual void SetWireframe(bool wireframe) = 0;

        virtual void SetCollideWithWorld(bool collide) = 0;

        virtual void SetRandomSeed(AZ::s32 seed) = 0;

        virtual EffectHandle PlayFromFrame(AZ::u32 startFrame) = 0;
    };

    using EffekseerEffectRequestBus = AZ::EBus<EffekseerEffectRequests>;

    class EffekseerEffectNotifications
        : public AZ::EBusTraits
    {
    public:
        using BusIdType = AZ::EntityId;
        static const AZ::EBusAddressPolicy AddressPolicy = AZ::EBusAddressPolicy::ById;
        static const AZ::EBusHandlerPolicy HandlerPolicy = AZ::EBusHandlerPolicy::Multiple;

        AZ_RTTI(EffekseerEffectNotifications, EffekseerEffectNotificationsTypeId);
        virtual ~EffekseerEffectNotifications() = default;

        virtual void OnEffectFinished(EffectHandle handle) = 0;
    };

    using EffekseerEffectNotificationBus = AZ::EBus<EffekseerEffectNotifications>;

    class EffekseerCollisionRequests : public AZ::EBusTraits
    {
    public:
        static const AZ::EBusHandlerPolicy HandlerPolicy = AZ::EBusHandlerPolicy::Single;
        static const AZ::EBusAddressPolicy AddressPolicy = AZ::EBusAddressPolicy::Single;

        virtual ~EffekseerCollisionRequests() = default;

        virtual bool QueryCollision(
            const AZ::Vector3& start, const AZ::Vector3& end, AZ::Vector3& outPosition, AZ::Vector3& outNormal) = 0;
    };

    using EffekseerCollisionRequestBus = AZ::EBus<EffekseerCollisionRequests>;

    namespace EffekseerCollision
    {
        bool Query(
            const AZ::Vector3& start, const AZ::Vector3& end, AZ::Vector3& outPosition, AZ::Vector3& outNormal);
    }

}
