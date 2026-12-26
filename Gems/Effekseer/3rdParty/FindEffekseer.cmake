#
# Copyright (c) Contributors to the Open 3D Engine Project.
# For complete copyright and license terms please see the LICENSE at the root of this distribution.
#
# SPDX-License-Identifier: Apache-2.0 OR MIT
#
#

if(TARGET 3rdParty::Effekseer AND TARGET 3rdParty::EffekseerRendererCommon)
    return()
endif()

block()
    set(EFFEKSEER_SOURCE_DIR ${CMAKE_CURRENT_LIST_DIR}/effekseer/src)

    set(EFFEKSEER_CORE_SOURCES
        Effekseer/Effekseer.Color.cpp
        Effekseer/Effekseer.CoordinateSystem.cpp
        Effekseer/Effekseer.CurveLoader.cpp
        Effekseer/Effekseer.DefaultEffectLoader.cpp
        Effekseer/Effekseer.DefaultFile.cpp
        Effekseer/Effekseer.Effect.cpp
        Effekseer/Effekseer.EffectNode.cpp
        Effekseer/Effekseer.EffectNodeModel.cpp
        Effekseer/Effekseer.EffectNodeRibbon.cpp
        Effekseer/Effekseer.EffectNodeRing.cpp
        Effekseer/Effekseer.EffectNodeRoot.cpp
        Effekseer/Effekseer.EffectNodeSprite.cpp
        Effekseer/Effekseer.EffectNodeTrack.cpp
        Effekseer/Effekseer.FCurves.cpp
        Effekseer/Effekseer.Instance.cpp
        Effekseer/Effekseer.InstanceChunk.cpp
        Effekseer/Effekseer.InstanceContainer.cpp
        Effekseer/Effekseer.InstanceGlobal.cpp
        Effekseer/Effekseer.InstanceGroup.cpp
        Effekseer/Effekseer.InternalScript.cpp
        Effekseer/Effekseer.Manager.cpp
        Effekseer/Effekseer.Matrix43.cpp
        Effekseer/Effekseer.Matrix44.cpp
        Effekseer/Effekseer.Random.cpp
        Effekseer/Effekseer.RectF.cpp
        Effekseer/Effekseer.RenderingTransform.cpp
        Effekseer/Effekseer.Resource.cpp
        Effekseer/Effekseer.ResourceManager.cpp
        Effekseer/Effekseer.Setting.cpp
        Effekseer/Effekseer.Vector2D.cpp
        Effekseer/Effekseer.Vector3D.cpp
        Effekseer/Effekseer.WorkerThread.cpp
        Effekseer/Material/Effekseer.CompiledMaterial.cpp
        Effekseer/Material/Effekseer.MaterialCompiler.cpp
        Effekseer/Material/Effekseer.MaterialFile.cpp
        Effekseer/IO/Effekseer.EfkEfcFactory.cpp
        Effekseer/Parameter/Effekseer.Collisions.cpp
        Effekseer/Parameter/Effekseer.Easing.cpp
        Effekseer/Parameter/Effekseer.GpuParticlesParameter.cpp
        Effekseer/Parameter/Effekseer.KillRules.cpp
        Effekseer/Parameter/Effekseer.Parameters.cpp
        Effekseer/Parameter/Effekseer.Rotation.cpp
        Effekseer/Parameter/Effekseer.Trigger.cpp
        Effekseer/Utils/Effekseer.CustomAllocator.cpp
        Effekseer/SIMD/Mat43f.cpp
        Effekseer/SIMD/Mat44f.cpp
        Effekseer/SIMD/Utils.cpp
        Effekseer/Noise/Effekseer.CurlNoise.cpp
        Effekseer/ForceField/Effekseer.ForceFields.cpp
        Effekseer/Model/Effekseer.Model.cpp
        Effekseer/Model/Effekseer.ModelLoader.cpp
        Effekseer/Model/Effekseer.PointCacheGenerator.cpp
        Effekseer/Model/Effekseer.ProceduralModelGenerator.cpp
        Effekseer/Model/Effekseer.SplineGenerator.cpp
        Effekseer/VectorField/Effekseer.VectorField.cpp
        Effekseer/VectorField/Effekseer.VectorFieldLoader.cpp
        Effekseer/Network/Effekseer.Client.cpp
        Effekseer/Network/Effekseer.Server.cpp
        Effekseer/Network/Effekseer.Session.cpp
        Effekseer/Network/Effekseer.Socket.cpp
    )

    set(EFFEKSEER_RENDERER_COMMON_SOURCES
        EffekseerRendererCommon/EffekseerRenderer.CommonUtils.cpp
        EffekseerRendererCommon/EffekseerRenderer.DDSTextureLoader.cpp
        EffekseerRendererCommon/EffekseerRenderer.GpuParticles.cpp
        EffekseerRendererCommon/EffekseerRenderer.ModelRendererBase.cpp
        EffekseerRendererCommon/EffekseerRenderer.PngTextureLoader.cpp
        EffekseerRendererCommon/EffekseerRenderer.RenderStateBase.cpp
        EffekseerRendererCommon/EffekseerRenderer.Renderer.cpp
        EffekseerRendererCommon/EffekseerRenderer.Renderer_Impl.cpp
        EffekseerRendererCommon/EffekseerRenderer.RibbonRendererBase.cpp
        EffekseerRendererCommon/EffekseerRenderer.RingRendererBase.cpp
        EffekseerRendererCommon/EffekseerRenderer.SpriteRendererBase.cpp
        EffekseerRendererCommon/EffekseerRenderer.TGATextureLoader.cpp
        EffekseerRendererCommon/EffekseerRenderer.TrackRendererBase.cpp
        EffekseerRendererCommon/GraphicsDeviceCPU.cpp
        EffekseerRendererCommon/ModelLoader.cpp
        EffekseerRendererCommon/TextureLoader.cpp
        EffekseerRendererCommon/VertexBuffer.cpp
    )

    list(TRANSFORM EFFEKSEER_CORE_SOURCES PREPEND "${EFFEKSEER_SOURCE_DIR}/Effekseer/")
    list(TRANSFORM EFFEKSEER_RENDERER_COMMON_SOURCES PREPEND "${EFFEKSEER_SOURCE_DIR}/EffekseerRendererCommon/")

    add_library(EffekseerStatic STATIC ${EFFEKSEER_CORE_SOURCES})

    target_include_directories(EffekseerStatic SYSTEM PUBLIC
        ${EFFEKSEER_SOURCE_DIR}/Effekseer
        ${EFFEKSEER_SOURCE_DIR}/EffekseerRendererCommon
        ${EFFEKSEER_SOURCE_DIR}/3rdParty
    )

    target_include_directories(EffekseerStatic SYSTEM PRIVATE
        ${CMAKE_CURRENT_LIST_DIR}/flatbuffers/include
    )

    target_compile_definitions(EffekseerStatic PRIVATE __EFFEKSEER_NETWORK_ENABLED__)

    if(WIN32)
        target_link_libraries(EffekseerStatic PUBLIC ws2_32)
    endif()

    add_library(EffekseerRendererCommonStatic STATIC ${EFFEKSEER_RENDERER_COMMON_SOURCES})
    target_link_libraries(EffekseerRendererCommonStatic PUBLIC EffekseerStatic)

    foreach(effekseer_target EffekseerStatic EffekseerRendererCommonStatic)
        if(MSVC)
            target_compile_options(${effekseer_target} PRIVATE /W0 /WX- /wd4267 /wd4244 /wd5233)
        else()
            target_compile_options(${effekseer_target} PRIVATE -w)
        endif()
        set_target_properties(${effekseer_target} PROPERTIES
            FOLDER "Gems/Effekseer/3rdParty"
            POSITION_INDEPENDENT_CODE ON)
    endforeach()

    find_package(Threads REQUIRED)
    target_link_libraries(EffekseerStatic PUBLIC Threads::Threads)

    add_library(3rdParty::Effekseer INTERFACE IMPORTED GLOBAL)
    target_link_libraries(3rdParty::Effekseer INTERFACE EffekseerStatic)

    add_library(3rdParty::EffekseerRendererCommon INTERFACE IMPORTED GLOBAL)
    target_link_libraries(3rdParty::EffekseerRendererCommon INTERFACE EffekseerRendererCommonStatic)
endblock()