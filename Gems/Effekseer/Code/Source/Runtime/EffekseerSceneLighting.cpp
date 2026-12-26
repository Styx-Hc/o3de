/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <Runtime/EffekseerSceneLighting.h>

#include <AzCore/Component/TransformBus.h>

#include <AzFramework/Spawnable/Spawnable.h>

#include <AtomLyIntegration/CommonFeatures/CoreLights/CoreLightsConstants.h>
#include <AtomLyIntegration/CommonFeatures/CoreLights/DirectionalLightBus.h>

#include <cmath>

namespace EffekseerGem
{
    namespace
    {
        constexpr float SmallestValidLength = 1e-6f;
    }

    float DirectionalLightLux(const AZ::Color& chroma, float intensity, AZ::Render::PhotometricUnit unit)
    {
        const AZ::Render::PhotometricValue value(intensity, chroma, unit);
        return value.GetCombinedIntensity(AZ::Render::PhotometricUnit::Lux);
    }

    float SunToEffekseerFactor(const AZ::Color& chroma, float intensity, AZ::Render::PhotometricUnit unit)
    {
        (void)chroma;
        const float lux = DirectionalLightLux(AZ::Color::CreateOne(), intensity, unit);
        const float anchorLux =
            DirectionalLightLux(AZ::Color::CreateOne(), kAnchorSunIntensity, kAnchorSunUnit);
        if (!(anchorLux > 0.0f))
        {
            return 1.0f;
        }
        const float factor = lux / anchorLux;
        return factor < 0.0f ? 0.0f : (factor > 1.0f ? 1.0f : factor);
    }

    AZ::Color SunToEffekseerColor(const AZ::Color& chroma, float intensity, AZ::Render::PhotometricUnit unit)
    {
        const float factor = SunToEffekseerFactor(chroma, intensity, unit);
        return AZ::Color(chroma.GetR() * factor, chroma.GetG() * factor, chroma.GetB() * factor, 1.0f);
    }

    AZ::Vector3 LightEntityDirection(const AZ::Transform& worldTransform)
    {
        const AZ::Vector3 basis = worldTransform.GetBasisY();
        const float length = basis.GetLength();
        if (length <= SmallestValidLength)
        {
            return AZ::Vector3::CreateAxisY();
        }
        return AZ::Vector3(basis.GetX() / length, basis.GetY() / length, basis.GetZ() / length);
    }

    EffekseerLightState SelectBrightestLight(const AZStd::vector<LightCandidate>& candidates)
    {
        EffekseerLightState best;
        float bestLux = -1.0f;
        for (const LightCandidate& candidate : candidates)
        {
            if (candidate.m_lux > bestLux)
            {
                bestLux = candidate.m_lux;
                best.m_hasLight = true;
                best.m_direction = candidate.m_direction;
                best.m_color = candidate.m_color;
            }
        }
        return best;
    }

    EffekseerSceneLighting* EffekseerSceneLighting::s_instance = nullptr;

    EffekseerSceneLighting::EffekseerSceneLighting() = default;

    EffekseerSceneLighting::~EffekseerSceneLighting()
    {
        BusDisconnect();
    }

    void EffekseerSceneLighting::CreateInstance()
    {
        if (s_instance == nullptr)
        {
            s_instance = new EffekseerSceneLighting();
            s_instance->BusConnect();
        }
    }

    void EffekseerSceneLighting::DestroyInstance()
    {
        delete s_instance;
        s_instance = nullptr;
    }

    EffekseerSceneLighting* EffekseerSceneLighting::GetInstance()
    {
        return s_instance;
    }

    void EffekseerSceneLighting::OnRootSpawnableReady(
        AZ::Data::Asset<AzFramework::Spawnable> rootSpawnable, [[maybe_unused]] uint32_t generation)
    {
        m_lightEntities.clear();
        if (rootSpawnable)
        {
            DiscoverLights(*rootSpawnable);
        }
        Refresh();
    }

    void EffekseerSceneLighting::OnRootSpawnableReleased([[maybe_unused]] uint32_t generation)
    {
        m_lightEntities.clear();
        m_snapshot = EffekseerLightState();
    }

    void EffekseerSceneLighting::DiscoverLights(const AzFramework::Spawnable& spawnable)
    {
        for (const auto& entity : spawnable.GetEntities())
        {
            if (entity == nullptr)
            {
                continue;
            }
            if (entity->FindComponent(AZ::Render::DirectionalLightComponentTypeId) != nullptr)
            {
                m_lightEntities.push_back(entity->GetId());
            }
        }
    }

    void EffekseerSceneLighting::RefreshIfDue()
    {
        if (++m_tickCount % kRefreshTickInterval == 0)
        {
            Refresh();
        }
    }

    void EffekseerSceneLighting::Refresh()
    {
        AZStd::vector<LightCandidate> candidates;
        candidates.reserve(m_lightEntities.size());
        AZStd::vector<AZ::EntityId> survivors;
        survivors.reserve(m_lightEntities.size());

        for (const AZ::EntityId& entityId : m_lightEntities)
        {
            auto* light = AZ::Render::DirectionalLightRequestBus::FindFirstHandler(entityId);
            auto* transform = AZ::TransformBus::FindFirstHandler(entityId);
            if (light == nullptr || transform == nullptr)
            {
                continue;
            }

            const AZ::Color chroma = light->GetColor();
            const float intensity = light->GetIntensity();
            const AZ::Render::PhotometricUnit unit = light->GetIntensityMode();

            LightCandidate candidate;
            candidate.m_id = entityId;
            candidate.m_lux = DirectionalLightLux(chroma, intensity, unit);
            candidate.m_direction = LightEntityDirection(transform->GetWorldTM());
            candidate.m_color = SunToEffekseerColor(chroma, intensity, unit);
            candidates.push_back(candidate);
            survivors.push_back(entityId);
        }

        m_lightEntities.swap(survivors);
        m_snapshot = SelectBrightestLight(candidates);
    }
}
