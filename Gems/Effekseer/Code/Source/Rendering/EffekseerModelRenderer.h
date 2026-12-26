/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#pragma once

#include <AzCore/std/smart_ptr/unique_ptr.h>

#include <EffekseerRendererCommon/EffekseerRenderer.ModelRendererBase.h>

#include "EffekseerAtomRenderer.h"

namespace EffekseerGem::Rendering
{
    class ModelRenderer final : public EffekseerRenderer::ModelRendererBase
    {
    public:
        explicit ModelRenderer(AtomRenderer* renderer);
        ~ModelRenderer() override;

        void BeginRendering(
            const Effekseer::ModelRenderer::NodeParameter& parameter, int32_t count, void* userData) override;
        void Rendering(
            const Effekseer::ModelRenderer::NodeParameter& parameter,
            const Effekseer::ModelRenderer::InstanceParameter& instanceParameter,
            void* userData) override;
        void EndRendering(const Effekseer::ModelRenderer::NodeParameter& parameter, void* userData) override;

    private:
        AtomRenderer* m_renderer = nullptr;

        AZStd::unique_ptr<AtomShader> m_shaderUnlit;
        AZStd::unique_ptr<AtomShader> m_shaderLit;
        AZStd::unique_ptr<AtomShader> m_shaderAdvancedUnlit;
        AZStd::unique_ptr<AtomShader> m_shaderAdvancedLit;
    };
}
