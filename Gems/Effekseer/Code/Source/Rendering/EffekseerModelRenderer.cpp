/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <Rendering/EffekseerModelRenderer.h>

#include <EffekseerInternal.h>

namespace EffekseerGem::Rendering
{
    namespace
    {
        AZStd::unique_ptr<AtomShader> CreateModelShader(EffekseerRenderer::RendererShaderType type, bool advanced)
        {
            auto shader = AZStd::make_unique<AtomShader>(type);
            shader->SetVertexConstantBufferSize(
                advanced
                    ? static_cast<int32_t>(sizeof(EffekseerRenderer::ModelRendererAdvancedVertexConstantBuffer<1>))
                    : static_cast<int32_t>(sizeof(EffekseerRenderer::ModelRendererVertexConstantBuffer<1>)));
            shader->SetPixelConstantBufferSize(static_cast<int32_t>(sizeof(EffekseerRenderer::PixelConstantBuffer)));
            return shader;
        }
    }

    ModelRenderer::ModelRenderer(AtomRenderer* renderer)
        : m_renderer(renderer)
    {
        VertexType = EffekseerRenderer::ModelRendererVertexType::Single;

        m_shaderUnlit = CreateModelShader(EffekseerRenderer::RendererShaderType::Unlit, false);
        m_shaderLit = CreateModelShader(EffekseerRenderer::RendererShaderType::Lit, false);
        m_shaderAdvancedUnlit = CreateModelShader(EffekseerRenderer::RendererShaderType::AdvancedUnlit, true);
        m_shaderAdvancedLit = CreateModelShader(EffekseerRenderer::RendererShaderType::AdvancedLit, true);
    }

    ModelRenderer::~ModelRenderer() = default;

    void ModelRenderer::BeginRendering(
        const Effekseer::ModelRenderer::NodeParameter& parameter, int32_t count, void* userData)
    {
        if (m_renderer == nullptr)
        {
            return;
        }

        BeginRendering_<AtomRenderer>(m_renderer, parameter, count, userData);
    }

    void ModelRenderer::Rendering(
        const Effekseer::ModelRenderer::NodeParameter& parameter,
        const Effekseer::ModelRenderer::InstanceParameter& instanceParameter,
        void* userData)
    {
        if (m_renderer == nullptr)
        {
            return;
        }

        Rendering_<AtomRenderer>(m_renderer, parameter, instanceParameter, userData);
    }

    void ModelRenderer::EndRendering(const Effekseer::ModelRenderer::NodeParameter& parameter, void* userData)
    {
        if (m_renderer == nullptr)
        {
            return;
        }

        EndRendering_<AtomRenderer, AtomShader, Effekseer::Model, false, 1>(
            m_renderer,
            m_shaderAdvancedLit.get(),
            m_shaderAdvancedUnlit.get(),
            nullptr,
            m_shaderLit.get(),
            m_shaderUnlit.get(),
            nullptr,
            parameter,
            userData);
    }
}
