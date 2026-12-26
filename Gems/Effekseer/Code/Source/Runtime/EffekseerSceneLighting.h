/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#pragma once

#include <AzCore/Component/EntityId.h>
#include <AzCore/Math/Color.h>
#include <AzCore/Math/Transform.h>
#include <AzCore/Math/Vector3.h>
#include <AzCore/std/containers/vector.h>

#include <Atom/Feature/CoreLights/PhotometricValue.h>

#include <AzFramework/Spawnable/RootSpawnableInterface.h>

namespace EffekseerGem
{
    struct EffekseerLightState
    {
        bool m_hasLight = false;
        AZ::Vector3 m_direction = AZ::Vector3(0.57735027f, 0.57735027f, 0.57735027f);
        AZ::Color m_color = AZ::Color::CreateOne();
    };

    constexpr float kAnchorSunIntensity = 4.0f;
    constexpr AZ::Render::PhotometricUnit kAnchorSunUnit = AZ::Render::PhotometricUnit::Ev100Illuminance;

    struct LightCandidate
    {
        AZ::EntityId m_id;
        float m_lux = 0.0f;
        AZ::Vector3 m_direction = AZ::Vector3::CreateAxisY();
        AZ::Color m_color = AZ::Color::CreateOne();
    };

    float DirectionalLightLux(const AZ::Color& chroma, float intensity, AZ::Render::PhotometricUnit unit);

    float SunToEffekseerFactor(const AZ::Color& chroma, float intensity, AZ::Render::PhotometricUnit unit);

    AZ::Color SunToEffekseerColor(const AZ::Color& chroma, float intensity, AZ::Render::PhotometricUnit unit);

    AZ::Vector3 LightEntityDirection(const AZ::Transform& worldTransform);

    EffekseerLightState SelectBrightestLight(const AZStd::vector<LightCandidate>& candidates);

    class EffekseerSceneLighting final : public AzFramework::RootSpawnableNotificationBus::Handler
    {
    public:
        ~EffekseerSceneLighting() override;

        static void CreateInstance();
        static void DestroyInstance();
        static EffekseerSceneLighting* GetInstance();

        void RefreshIfDue();

        const EffekseerLightState& GetSnapshot() const
        {
            return m_snapshot;
        }

    private:
        EffekseerSceneLighting();

        void OnRootSpawnableReady(AZ::Data::Asset<AzFramework::Spawnable> rootSpawnable, uint32_t generation) override;
        void OnRootSpawnableReleased(uint32_t generation) override;

        void DiscoverLights(const AzFramework::Spawnable& spawnable);
        void Refresh();

        static constexpr uint32_t kRefreshTickInterval = 15;

        AZStd::vector<AZ::EntityId> m_lightEntities;
        EffekseerLightState m_snapshot;
        uint32_t m_tickCount = 0;
        static EffekseerSceneLighting* s_instance;
    };
}
