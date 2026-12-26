/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#pragma once

#include <AzCore/Math/Matrix4x4.h>
#include <AzCore/std/containers/vector.h>
#include <AzCore/std/functional.h>
#include <AzCore/std/string/string.h>
#include <AzCore/std/smart_ptr/unique_ptr.h>

#include <Atom/RHI/ImageView.h>
#include <Atom/RPI.Public/DynamicDraw/DynamicDrawContext.h>
#include <Atom/RPI.Reflect/Image/Image.h>
#include <Atom/RHI.Reflect/Viewport.h>
#include <Atom/RPI.Public/Shader/Shader.h>

#include <Effekseer.h>
#include <Effekseer/EffekseerMaterialAsset.h>
#include <EffekseerRendererCommon/EffekseerRenderer.CommonUtils.h>
#include <EffekseerRendererCommon/EffekseerRenderer.RenderStateBase.h>
#include <EffekseerRendererCommon/EffekseerRenderer.Renderer.h>
#include <EffekseerRendererCommon/EffekseerRenderer.StandardRenderer.h>

namespace EffekseerGem::Rendering
{
    class AtomRenderer;
    class GpuParticleBackend;

    struct AtomParticleVertex
    {
        float m_position[3];
        AZ::u8 m_color[4];
        AZ::u8 m_normal[4];
        float m_uv[2];
        float m_uvDistortion[2];
        float m_alphaThreshold = 0.0f;
        float m_alphaUV[2];
        float m_blendUV[2];
        float m_blendAlphaUV[2];
        float m_blendUVDistortionUV[2];
        float m_flipbookIndexAndNextRate = 0.0f;
        AZ::u8 m_tangent[4];
    };
    static_assert(sizeof(AtomParticleVertex) == 80, "AtomParticleVertex must match the AZSL input stream layout");

    struct AtomModelVertex
    {
        float m_position[3];
        float m_normal[3];
        float m_uv[2];
        AZ::u8 m_color[4];
    };
    static_assert(sizeof(AtomModelVertex) == 36, "AtomModelVertex must match the AZSL input stream layout");

    struct AtomMaterialVertex
    {
        float m_position[3];
        AZ::u8 m_color[4];
        AZ::u8 m_normal[4];
        AZ::u8 m_tangent[4];
        float m_uv1[2];
        float m_uv2[2];
        float m_particleTime[2];
        float m_customData1[4];
        float m_customData2[4];
    };
    static_assert(sizeof(AtomMaterialVertex) == 80, "AtomMaterialVertex must match the material AZSL input stream");

    struct AtomModelDrawUniforms
    {
        Effekseer::Matrix44 m_cameraProjection;
        Effekseer::Matrix44 m_modelToWorld;
        float m_color[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
        float m_uvRect[4] = { 0.0f, 0.0f, 1.0f, 1.0f };
        float m_lightDirection[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
        float m_lightColor[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
        float m_lightAmbient[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
        bool m_lit = false;
    };

    AZ::Matrix4x4 ComposeModelWorldToClip(
        const Effekseer::Matrix44& cameraProjection, const Effekseer::Matrix44& modelToWorld);

    class AtomTexture final : public Effekseer::Backend::Texture
    {
    public:
        AtomTexture(AZ::Data::Instance<AZ::RPI::Image> image, const AZ::RHI::ImageView* imageView);

        const AZ::RHI::ImageView* GetImageView() const;

    private:
        AZ::Data::Instance<AZ::RPI::Image> m_image;
        const AZ::RHI::ImageView* m_imageView = nullptr;
    };

    class AtomVertexBuffer final : public Effekseer::Backend::VertexBuffer
    {
    public:
        AtomVertexBuffer(int32_t size, const void* initialData);

        void UpdateData(const void* src, int32_t size, int32_t offset) override;

        const AZ::u8* GetData() const;
        int32_t GetSize() const;

    private:
        AZStd::vector<AZ::u8> m_data;
    };

    class AtomIndexBuffer final : public Effekseer::Backend::IndexBuffer
    {
    public:
        AtomIndexBuffer(int32_t elementCount, const void* initialData, Effekseer::Backend::IndexBufferStrideType stride);

        void UpdateData(const void* src, int32_t size, int32_t offset) override;

        const AZ::u8* GetData() const;

        int32_t GetSize() const;

    private:
        AZStd::vector<AZ::u8> m_data;
    };

    class AtomGraphicsDevice final : public Effekseer::Backend::GraphicsDevice
    {
    public:
        AtomGraphicsDevice();
        ~AtomGraphicsDevice() override;

        Effekseer::Backend::VertexBufferRef CreateVertexBuffer(int32_t size, const void* initialData, bool isDynamic) override;

        Effekseer::Backend::IndexBufferRef CreateIndexBuffer(
            int32_t elementCount, const void* initialData, Effekseer::Backend::IndexBufferStrideType stride) override;

        bool UpdateVertexBuffer(Effekseer::Backend::VertexBufferRef& buffer, int32_t size, int32_t offset, const void* data) override;

        bool UpdateIndexBuffer(Effekseer::Backend::IndexBufferRef& buffer, int32_t size, int32_t offset, const void* data) override;

        std::string GetDeviceName() const override;

        Effekseer::Backend::UniformBufferRef CreateUniformBuffer(int32_t size, const void* initialData) override;
        bool UpdateUniformBuffer(
            Effekseer::Backend::UniformBufferRef& buffer, int32_t size, int32_t offset, const void* data) override;
        Effekseer::Backend::StorageBufferRef CreateStorageBuffer(
            int32_t elementCount, int32_t elementSize, const void* initialData, Effekseer::Backend::StorageBufferUsage usage) override;
        Effekseer::Backend::TextureRef CreateTexture(
            const Effekseer::Backend::TextureParameter& param, const Effekseer::CustomVector<uint8_t>& initialData) override;
        Effekseer::Backend::VertexLayoutRef CreateVertexLayout(
            const Effekseer::Backend::VertexLayoutElement* elements, int32_t elementCount) override;
        Effekseer::Backend::PipelineStateRef CreatePipelineState(const Effekseer::Backend::PipelineStateParameter& param) override;
        void Dispatch(const Effekseer::Backend::DispatchParameter& param) override;
        void Draw(const Effekseer::Backend::DrawParameter& param) override;

        GpuParticleBackend* GetGpuParticles() const;

    private:
        AZStd::unique_ptr<GpuParticleBackend> m_gpuParticles;
    };

    class AtomShader : public EffekseerRenderer::ShaderBase
    {
    public:
        explicit AtomShader(EffekseerRenderer::RendererShaderType type);

        void SetVertexConstantBufferSize(int32_t size) override;
        void SetPixelConstantBufferSize(int32_t size) override;
        void* GetVertexConstantBuffer() override;
        void* GetPixelConstantBuffer() override;
        void SetConstantBuffer() override;

        EffekseerRenderer::RendererShaderType GetType() const;
        bool IsLit() const;
        int32_t GetVertexConstantBufferSize() const;
        int32_t GetPixelConstantBufferSize() const;

        virtual bool IsMaterialShader() const
        {
            return false;
        }

    private:
        EffekseerRenderer::RendererShaderType m_type;
        AZStd::vector<AZ::u8> m_vertexConstants;
        AZStd::vector<AZ::u8> m_pixelConstants;
    };

    class AtomMaterialShader final : public AtomShader
    {
    public:
        AtomMaterialShader(
            const AZ::Data::Instance<AZ::RPI::Shader>& materialShader,
            const AZ::Data::Asset<EffekseerMaterialAsset>& materialAsset,
            bool lit,
            bool isRefractionVariant = false);

        const AZ::Data::Instance<AZ::RPI::Shader>& GetMaterialShader() const;
        const AZ::Data::Asset<EffekseerMaterialAsset>& GetMaterialAsset() const;

        bool IsMaterialShader() const override
        {
            return true;
        }

        bool IsRefractionVariant() const
        {
            return m_isRefractionVariant;
        }

        struct SrgIndices
        {
            AZ::RHI::ShaderInputConstantIndex m_worldToClip;
            AZ::RHI::ShaderInputConstantIndex m_uvInversed;
            AZ::RHI::ShaderInputConstantIndex m_predefined;
            AZ::RHI::ShaderInputConstantIndex m_cameraPosition;
            AZ::RHI::ShaderInputConstantIndex m_lightDirection;
            AZ::RHI::ShaderInputConstantIndex m_lightColor;
            AZ::RHI::ShaderInputConstantIndex m_lightAmbient;
            AZStd::vector<AZ::RHI::ShaderInputConstantIndex> m_uniforms;
            AZStd::vector<AZ::RHI::ShaderInputConstantIndex> m_gradientConstants;
            AZStd::vector<AZ::RHI::ShaderInputImageIndex> m_textures;
            AZStd::vector<AZ::RHI::ShaderInputSamplerIndex> m_samplers;
            AZ::RHI::ShaderInputConstantIndex m_cameraToView;
            AZ::RHI::ShaderInputImageIndex m_background;
            AZ::RHI::ShaderInputSamplerIndex m_backgroundSampler;
            bool m_valid = false;
        };

        const SrgIndices* GetSrgIndices();

    private:
        AZ::Data::Instance<AZ::RPI::Shader> m_materialShader;
        AZ::Data::Asset<EffekseerMaterialAsset> m_materialAsset;
        SrgIndices m_indices;
        bool m_indicesResolved = false;
        bool m_isRefractionVariant = false;
    };

    class AtomRenderState final : public EffekseerRenderer::RenderStateBase
    {
    public:
        void Update(bool forced) override;
    };

    class AtomRenderer final
        : public EffekseerRenderer::Renderer
        , public Effekseer::ReferenceObject
    {
    public:
        static EffekseerRenderer::RendererRef Create(int32_t squareMaxCount);

        AtomRenderer();
        ~AtomRenderer() override;

        bool Initialize(int32_t squareMaxCount);

        void SetRenderTarget(AZ::RPI::DynamicDrawContext* drawContext);

        void SetModelRenderTarget(AZ::RPI::DynamicDrawContext* drawContext);

        bool HasModelRenderTarget() const;

        void SetViewport(uint32_t x, uint32_t y, uint32_t width, uint32_t height);

        void SetWorldToClipMatrix(const AZ::Matrix4x4& worldToClip);

        void SetViewMatrix(const AZ::Matrix4x4& view);

        void SetDepthIsReversed(bool reversed);

        void SetDepthImageView(const AZ::RHI::ImageView* imageView);

        enum class DrawPhase
        {
            All,
            Background,
            Refraction,
        };
        void SetDrawPhase(DrawPhase phase);

        int32_t GetDrawCallCount() const;

        AZ::RPI::DynamicDrawContext* GetRenderTarget() const;

        using MaterialContextProvider = AZStd::function<AZ::RPI::DynamicDrawContext*(const AZ::Data::Instance<AZ::RPI::Shader>&)>;
        void SetMaterialContextProvider(MaterialContextProvider provider);

        void OnLostDevice() override;
        void OnResetDevice() override;
        void SetRestorationOfStatesFlag(bool flag) override;
        bool BeginRendering() override;
        bool EndRendering() override;
        void SetRenderMode(Effekseer::RenderMode renderMode) override;
        int32_t GetSquareMaxCount() const override;
        Effekseer::SpriteRendererRef CreateSpriteRenderer() override;
        Effekseer::RibbonRendererRef CreateRibbonRenderer() override;
        Effekseer::RingRendererRef CreateRingRenderer() override;
        Effekseer::ModelRendererRef CreateModelRenderer() override;
        Effekseer::TrackRendererRef CreateTrackRenderer() override;
        Effekseer::TextureLoaderRef CreateTextureLoader(Effekseer::FileInterfaceRef fileInterface) override;
        Effekseer::ModelLoaderRef CreateModelLoader(Effekseer::FileInterfaceRef fileInterface) override;
        Effekseer::MaterialLoaderRef CreateMaterialLoader(Effekseer::FileInterfaceRef fileInterface) override;
        void ResetRenderState() override;
        EffekseerRenderer::DistortingCallback* GetDistortingCallback() override;
        void SetDistortingCallback(EffekseerRenderer::DistortingCallback* callback) override;
        Effekseer::Backend::TextureRef CreateProxyTexture(EffekseerRenderer::ProxyTextureType type) override;
        void DeleteProxyTexture(Effekseer::Backend::TextureRef& texture) override;
        Effekseer::Backend::GraphicsDeviceRef GetGraphicsDevice() const override;

        GpuParticleBackend* GetGpuParticles() const;

        EffekseerRenderer::RenderStateBase* GetRenderState();
        EffekseerRenderer::StandardRenderer<AtomRenderer, AtomShader>* GetStandardRenderer();

        Effekseer::Backend::IndexBufferRef GetIndexBuffer();

        void SetVertexBuffer(const Effekseer::Backend::VertexBufferRef& vertexBuffer, int32_t stride);
        void SetIndexBuffer(const Effekseer::Backend::IndexBufferRef& indexBuffer);
        void SetLayout(AtomShader* shader);
        void DrawSprites(int32_t spriteCount, int32_t vertexOffset);
        void DrawPolygon(int32_t vertexCount, int32_t indexCount);
        void DrawPolygonInstanced(int32_t vertexCount, int32_t indexCount, int32_t instanceCount);

        void BeginShader(AtomShader* shader);
        void EndShader(AtomShader* shader);
        void SetVertexBufferToShader(const void* data, int32_t size, int32_t dstOffset);
        void SetPixelBufferToShader(const void* data, int32_t size, int32_t dstOffset);
        void SetTextures(AtomShader* shader, Effekseer::Backend::TextureRef* textures, int32_t count);

        int GetRef() override;
        int AddRef() override;
        int Release() override;

    private:
        void ApplyDrawStates(AZ::RPI::DynamicDrawContext& drawContext);
        void RepackVertices(int32_t vertexCount, int32_t vertexOffset);
        void RepackModelVertices(int32_t vertexCount, int32_t vertexOffset);
        bool BindDrawSrg(AZ::Data::Instance<AZ::RPI::ShaderResourceGroup>& outSrg);
        bool BindModelDrawSrg(
            const AtomModelDrawUniforms& uniforms,
            const AZ::Matrix4x4& worldToClip,
            const AZ::Matrix4x4& modelToWorld,
            AZ::Data::Instance<AZ::RPI::ShaderResourceGroup>& outSrg);
        bool DecodeModelUniforms(AtomModelDrawUniforms& outUniforms) const;
        void CacheShaderInputIndices(AZ::Data::Instance<AZ::RPI::ShaderResourceGroup>& srg);
        void CacheModelShaderInputIndices(AZ::Data::Instance<AZ::RPI::ShaderResourceGroup>& srg);

        void DrawMaterialSprites(AtomMaterialShader& shader, int32_t spriteCount, int32_t vertexOffset);

        void DrawPolygonWithMaterial(int32_t vertexCount, int32_t indexCount);
        void RepackMaterialVertices(int32_t vertexCount, int32_t vertexOffset, bool simpleVertex);
        bool BindMaterialDrawSrg(
            AtomMaterialShader& shader, AZ::Data::Instance<AZ::RPI::ShaderResourceGroup>& outSrg,
            const AZ::Matrix4x4& worldToClip, size_t predefinedOffset, size_t uniformBaseOffset);

        int32_t m_squareMaxCount = 0;
        bool m_initialized = false;
        bool m_depthIsReversed = true;
        const AZ::RHI::ImageView* m_depthImageView = nullptr;

        Effekseer::Backend::GraphicsDeviceRef m_graphicsDevice;
        AZStd::unique_ptr<AtomRenderState> m_renderState;
        AZStd::unique_ptr<EffekseerRenderer::StandardRenderer<AtomRenderer, AtomShader>> m_standardRenderer;
        EffekseerRenderer::DistortingCallback* m_distortingCallback = nullptr;

        Effekseer::Backend::IndexBufferRef m_indexBuffer;
        Effekseer::Backend::VertexBufferRef m_vertexBuffer;
        int32_t m_vertexStride = 0;
        AtomShader* m_currentShader = nullptr;
        DrawPhase m_drawPhase = DrawPhase::All;
        bool IsCurrentBatchRefraction() const;
        bool ShouldDrawCurrentBatch() const;
        Effekseer::Backend::TextureRef m_currentTexture;
        AZStd::vector<Effekseer::Backend::TextureRef> m_currentTextures;

        MaterialContextProvider m_materialContextProvider;

        AZ::RPI::DynamicDrawContext* m_drawContext = nullptr;
        AZ::RPI::DynamicDrawContext* m_modelDrawContext = nullptr;
        AZ::RHI::Viewport m_viewport;
        bool m_hasViewport = false;
        AZ::Matrix4x4 m_worldToClip = AZ::Matrix4x4::CreateIdentity();
        AZ::Matrix4x4 m_view = AZ::Matrix4x4::CreateIdentity();

        AZStd::vector<AtomParticleVertex> m_vertices;
        AZStd::vector<AZ::u32> m_indices;
        AZStd::vector<AtomModelVertex> m_modelVertices;
        AZStd::vector<AtomMaterialVertex> m_materialVertices;

        Effekseer::Backend::IndexBufferRef m_modelIndexBuffer;

        bool m_srgIndicesValid = false;
        bool m_loggedMissingDrawLayout = false;
        bool m_loggedMissingMaterialLayout = false;
        AZ::RHI::ShaderInputConstantIndex m_worldToClipIndex;
        AZ::RHI::ShaderInputConstantIndex m_uvInversedIndex;
        AZ::RHI::ShaderInputConstantIndex m_lightDirectionIndex;
        AZ::RHI::ShaderInputConstantIndex m_lightColorIndex;
        AZ::RHI::ShaderInputConstantIndex m_lightAmbientIndex;
        AZ::RHI::ShaderInputConstantIndex m_modeIndex;
        AZ::RHI::ShaderInputConstantIndex m_edgeColorIndex;
        AZ::RHI::ShaderInputConstantIndex m_edgeParamsIndex;
        AZ::RHI::ShaderInputConstantIndex m_uvDistortionParamsIndex;
        AZ::RHI::ShaderInputImageIndex m_uvDistortionTextureIndex;
        AZ::RHI::ShaderInputSamplerIndex m_uvDistortionSamplerIndex;
        AZ::RHI::ShaderInputConstantIndex m_blendParamsIndex;
        AZ::RHI::ShaderInputImageIndex m_alphaTextureIndex;
        AZ::RHI::ShaderInputImageIndex m_blendTextureIndex;
        AZ::RHI::ShaderInputImageIndex m_blendAlphaTextureIndex;
        AZ::RHI::ShaderInputImageIndex m_blendUVDistortionTextureIndex;
        AZ::RHI::ShaderInputSamplerIndex m_alphaSamplerIndex;
        AZ::RHI::ShaderInputSamplerIndex m_blendSamplerIndex;
        AZ::RHI::ShaderInputSamplerIndex m_blendAlphaSamplerIndex;
        AZ::RHI::ShaderInputSamplerIndex m_blendUVDistortionSamplerIndex;
        AZ::RHI::ShaderInputConstantIndex m_flipbookParamsIndex;
        AZ::RHI::ShaderInputConstantIndex m_flipbookParams2Index;
        AZ::RHI::ShaderInputConstantIndex m_flipbookInterpIndex;
        AZ::RHI::ShaderInputConstantIndex m_softParticleParamsIndex;
        AZ::RHI::ShaderInputConstantIndex m_reconstruction1Index;
        AZ::RHI::ShaderInputConstantIndex m_reconstruction2Index;
        AZ::RHI::ShaderInputConstantIndex m_screenSizeIndex;
        AZ::RHI::ShaderInputSamplerIndex m_depthSamplerIndex;
        AZ::RHI::ShaderInputImageIndex m_depthTextureIndex;
        AZ::RHI::ShaderInputImageIndex m_textureIndex;
        AZ::RHI::ShaderInputSamplerIndex m_samplerIndex;
        AZ::RHI::ShaderInputConstantIndex m_distortionParamsIndex;
        AZ::RHI::ShaderInputImageIndex m_backgroundTextureIndex;
        AZ::RHI::ShaderInputSamplerIndex m_backgroundSamplerIndex;

        bool m_modelSrgIndicesValid = false;
        bool m_loggedMissingModelLayout = false;
        AZ::RHI::ShaderInputConstantIndex m_modelWorldToClipIndex;
        AZ::RHI::ShaderInputConstantIndex m_modelToWorldIndex;
        AZ::RHI::ShaderInputConstantIndex m_modelUvRectIndex;
        AZ::RHI::ShaderInputConstantIndex m_modelColorIndex;
        AZ::RHI::ShaderInputConstantIndex m_modelModeIndex;
        AZ::RHI::ShaderInputConstantIndex m_modelLightDirectionIndex;
        AZ::RHI::ShaderInputConstantIndex m_modelLightColorIndex;
        AZ::RHI::ShaderInputConstantIndex m_modelLightAmbientIndex;
        AZ::RHI::ShaderInputImageIndex m_modelTextureIndex;
        AZ::RHI::ShaderInputSamplerIndex m_modelSamplerIndex;

        int32_t m_drawCallCount = 0;
    };
}
