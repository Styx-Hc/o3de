#
# Copyright (c) Contributors to the Open 3D Engine Project.
# For complete copyright and license terms please see the LICENSE at the root of this distribution.
#
# SPDX-License-Identifier: Apache-2.0 OR MIT
#
#

o3de_pal_dir(pal_dir ${CMAKE_CURRENT_LIST_DIR}/Platform/${PAL_PLATFORM_NAME} "${gem_restricted_path}" "${gem_path}" "${gem_parent_relative_path}")

include(${pal_dir}/PAL_${PAL_PLATFORM_NAME_LOWERCASE}.cmake)

if(NOT PAL_TRAIT_EFFEKSEER_SUPPORTED)
    return()
endif()

ly_parse_third_party_dependencies(3rdParty::Effekseer 3rdParty::EffekseerRendererCommon)

ly_add_target(
    NAME ${gem_name}.API INTERFACE
    NAMESPACE Gem
    FILES_CMAKE
        effekseer_api_files.cmake
        ${pal_dir}/effekseer_api_files.cmake
    INCLUDE_DIRECTORIES
        INTERFACE
            Include
    BUILD_DEPENDENCIES
        INTERFACE
            AZ::AzCore
)

ly_add_target(
    NAME ${gem_name}.AssetUtils STATIC
    NAMESPACE Gem
    FILES_CMAKE
        effekseer_assetutils_files.cmake
    INCLUDE_DIRECTORIES
        PUBLIC
            Include
        PRIVATE
            Source
    BUILD_DEPENDENCIES
        PUBLIC
            AZ::AzCore
            Gem::${gem_name}.API
            3rdParty::ZLIB
        PRIVATE
            3rdParty::Effekseer
)

ly_add_target(
    NAME ${gem_name}.Private.Object STATIC
    NAMESPACE Gem
    FILES_CMAKE
        effekseer_private_files.cmake
        ${pal_dir}/effekseer_private_files.cmake
    TARGET_PROPERTIES
        O3DE_PRIVATE_TARGET TRUE
    INCLUDE_DIRECTORIES
        PRIVATE
            Include
            Source
    BUILD_DEPENDENCIES
        PUBLIC
            AZ::AzCore
            AZ::AzFramework
            Gem::${gem_name}.AssetUtils
            Gem::Atom_RPI.Public
        PRIVATE
            3rdParty::Effekseer
            3rdParty::EffekseerRendererCommon
            Gem::MiniAudio.API
            3rdParty::miniaudio
            Gem::CommonFeaturesAtom.Static
            Gem::Atom_Feature_Common
)

if(WIN32)
    target_link_libraries(${gem_name}.Private.Object PRIVATE ole32 uuid winmm)
endif()

ly_add_target(
    NAME ${gem_name} ${PAL_TRAIT_MONOLITHIC_DRIVEN_MODULE_TYPE}
    NAMESPACE Gem
    FILES_CMAKE
        effekseer_shared_files.cmake
        ${pal_dir}/effekseer_shared_files.cmake
    INCLUDE_DIRECTORIES
        PUBLIC
            Include
        PRIVATE
            Source
    BUILD_DEPENDENCIES
        PUBLIC
            Gem::${gem_name}.API
        PRIVATE
            Gem::${gem_name}.Private.Object
)

ly_add_source_properties(
SOURCES
    Source/Clients/EffekseerModule.cpp
PROPERTY COMPILE_DEFINITIONS
    VALUES
        O3DE_GEM_NAME=${gem_name}
        O3DE_GEM_VERSION=${gem_version})

ly_create_alias(NAME ${gem_name}.Clients NAMESPACE Gem TARGETS Gem::${gem_name})
ly_create_alias(NAME ${gem_name}.Servers NAMESPACE Gem TARGETS Gem::${gem_name})
ly_create_alias(NAME ${gem_name}.Unified NAMESPACE Gem TARGETS Gem::${gem_name})

ly_create_alias(NAME ${gem_name}.Clients.API NAMESPACE Gem TARGETS Gem::${gem_name}.API)
ly_create_alias(NAME ${gem_name}.Servers.API NAMESPACE Gem TARGETS Gem::${gem_name}.API)
ly_create_alias(NAME ${gem_name}.Unified.API NAMESPACE Gem TARGETS Gem::${gem_name}.API)

o3de_add_variant_dependencies_for_gem_dependencies(GEM_NAME ${gem_name} VARIANTS Clients Servers Unified)

if(PAL_TRAIT_BUILD_HOST_TOOLS)
    ly_add_target(
        NAME ${gem_name}.Editor.API INTERFACE
        NAMESPACE Gem
        FILES_CMAKE
            effekseer_editor_api_files.cmake
            ${pal_dir}/effekseer_editor_api_files.cmake
        INCLUDE_DIRECTORIES
            INTERFACE
                Include
        BUILD_DEPENDENCIES
            INTERFACE
                AZ::AzToolsFramework
    )

    ly_add_target(
        NAME ${gem_name}.Editor.Private.Object STATIC
        NAMESPACE Gem
        FILES_CMAKE
            effekseer_editor_private_files.cmake
            ${pal_dir}/effekseer_editor_private_files.cmake
        TARGET_PROPERTIES
            O3DE_PRIVATE_TARGET TRUE
        INCLUDE_DIRECTORIES
            PRIVATE
                Include
                Source
        BUILD_DEPENDENCIES
            PUBLIC
                AZ::AzToolsFramework
                Gem::${gem_name}.Private.Object
                3rdParty::Effekseer
                3rdParty::EffekseerRendererCommon
                Gem::Atom_Feature_Common
    )

    ly_add_target(
        NAME ${gem_name}.Editor GEM_MODULE
        NAMESPACE Gem
        FILES_CMAKE
            effekseer_editor_shared_files.cmake
            ${pal_dir}/effekseer_editor_shared_files.cmake
        INCLUDE_DIRECTORIES
            PRIVATE
                Source
            PUBLIC
                Include
        BUILD_DEPENDENCIES
            PUBLIC
                Gem::${gem_name}.Editor.API
            PRIVATE
                Gem::${gem_name}.Editor.Private.Object
    )

    ly_add_source_properties(
    SOURCES
        Source/Tools/EffekseerEditorModule.cpp
    PROPERTY COMPILE_DEFINITIONS
        VALUES
            O3DE_GEM_NAME=${gem_name}
            O3DE_GEM_VERSION=${gem_version})

    ly_create_alias(NAME ${gem_name}.Tools NAMESPACE Gem TARGETS Gem::${gem_name}.Editor)
    ly_create_alias(NAME ${gem_name}.Tools.API NAMESPACE Gem TARGETS Gem::${gem_name}.Editor.API)
    ly_create_alias(NAME ${gem_name}.Builders.API NAMESPACE Gem TARGETS Gem::${gem_name}.Editor.API)

    ly_add_target(
        NAME ${gem_name}.MaterialGen EXECUTABLE
        NAMESPACE Gem
        FILES_CMAKE
            effekseer_materialgen_files.cmake
        INCLUDE_DIRECTORIES
            PRIVATE
                Source
    )

    ly_add_target(
        NAME ${gem_name}.Builders.Private.Object STATIC
        NAMESPACE Gem
        FILES_CMAKE
            effekseer_builders_files.cmake
        TARGET_PROPERTIES
            O3DE_PRIVATE_TARGET TRUE
        INCLUDE_DIRECTORIES
            PRIVATE
                Include
                Source
            PUBLIC
                Include
        BUILD_DEPENDENCIES
            PUBLIC
                AZ::AzCore
                AZ::AzFramework
                AZ::AssetBuilderSDK
                Gem::${gem_name}.AssetUtils
    )

    ly_add_target(
        NAME ${gem_name}.AssetBuilders GEM_MODULE
        NAMESPACE Gem
        FILES_CMAKE
            effekseer_builders_shared_files.cmake
        INCLUDE_DIRECTORIES
            PRIVATE
                Source
            PUBLIC
                Include
        BUILD_DEPENDENCIES
            PRIVATE
                Gem::${gem_name}.Builders.Private.Object
    )

    ly_add_source_properties(
    SOURCES
        Source/Tools/EffekseerBuilderModule.cpp
    PROPERTY COMPILE_DEFINITIONS
        VALUES
            O3DE_GEM_NAME=${gem_name}
            O3DE_GEM_VERSION=${gem_version})

    ly_create_alias(NAME ${gem_name}.Builders NAMESPACE Gem
        TARGETS
            Gem::${gem_name}.Editor
            Gem::${gem_name}.AssetBuilders)

    o3de_add_variant_dependencies_for_gem_dependencies(GEM_NAME ${gem_name} VARIANTS Tools Builders)
endif()

if(PAL_TRAIT_BUILD_TESTS_SUPPORTED)
    if(PAL_TRAIT_EFFEKSEER_TEST_SUPPORTED)
        ly_add_target(
            NAME ${gem_name}.Tests ${PAL_TRAIT_TEST_TARGET_TYPE}
            NAMESPACE Gem
            FILES_CMAKE
                effekseer_tests_files.cmake
            INCLUDE_DIRECTORIES
                PRIVATE
                    Tests
                    Source
                    Include
            BUILD_DEPENDENCIES
                PRIVATE
                    AZ::AzTest
                    AZ::AzFramework
                    Gem::${gem_name}.API
                    Gem::${gem_name}.AssetUtils
                    Gem::${gem_name}.Private.Object
                    3rdParty::Effekseer
                    3rdParty::EffekseerRendererCommon
                    Gem::CommonFeaturesAtom.Static
                    Gem::Atom_Feature_Common
        )

        ly_add_googletest(
            NAME Gem::${gem_name}.Tests
        )

        target_compile_definitions(${gem_name}.Tests PRIVATE
            EFFEKSEER_GEM_SOURCE_DIR="${gem_path}")

        get_property(effekseerPhysXRoot GLOBAL PROPERTY "@GEMROOT:PhysX5@")
        if(effekseerPhysXRoot)
            ly_add_target(
                NAME ${gem_name}.Physics.Tests ${PAL_TRAIT_TEST_TARGET_TYPE}
                NAMESPACE Gem
                FILES_CMAKE
                    effekseer_physx_tests_files.cmake
                INCLUDE_DIRECTORIES
                    PRIVATE
                        Tests
                        Source
                        Include
                BUILD_DEPENDENCIES
                    PRIVATE
                        AZ::AzTest
                        AZ::AzFramework
                        Gem::${gem_name}.API
                        Gem::${gem_name}.Private.Object
                        Gem::PhysX5.Static
                RUNTIME_DEPENDENCIES
                    Gem::PhysX5
            )

            ly_add_googletest(
                NAME Gem::${gem_name}.Physics.Tests
            )
        endif()
    endif()
endif()

