# Jolt is pinned by the repository. Never fetch dependencies at configure time.
function(boon_add_jolt)
    if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/external/JoltPhysics/Build/CMakeLists.txt")
        message(FATAL_ERROR "Missing Boon/external/JoltPhysics. Initialize the repository submodules before building.")
    endif()
    # Follow the host CRT and compiler flags. Do not require AVX on the host.
    foreach(flag IN ITEMS JPH_BUILD_SHARED_LIBS USE_STATIC_MSVC_RUNTIME_LIBRARY
            OVERRIDE_CXX_FLAGS INTERPROCEDURAL_OPTIMIZATION FLOATING_POINT_EXCEPTIONS_ENABLED
            ENABLE_ALL_WARNINGS ENABLE_INSTALL DEBUG_RENDERER_IN_DEBUG_AND_RELEASE
            PROFILER_IN_DEBUG_AND_RELEASE ENABLE_OBJECT_STREAM JPH_USE_DX12 JPH_USE_VK
            JPH_USE_MTL JPH_USE_CPU_COMPUTE USE_AVX USE_AVX2 USE_AVX512 USE_F16C
            USE_FMADD USE_LZCNT USE_TZCNT USE_SSE4_1 USE_SSE4_2)
        set(${flag} OFF)
    endforeach()
    # Game projects can set CMAKE_CXX_FLAGS to an empty string. Preserve
    # their exception model without Jolt stripping /EHsc from an empty list.
    set(CPP_EXCEPTIONS_ENABLED ON)
    set(OBJECT_LAYER_BITS 32 CACHE STRING "Boon collision layer and mask bits" FORCE)
    add_subdirectory(external/JoltPhysics/Build EXCLUDE_FROM_ALL)
endfunction()
boon_add_jolt()
