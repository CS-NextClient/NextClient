include(ExternalProject)

if (POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW)
endif ()

set(sdl2_patch "${CMAKE_CURRENT_LIST_DIR}/PatchSDL2DisplayMode.cmake")
ExternalProject_Add(nextclient-sdl2
        PREFIX "${CMAKE_CURRENT_BINARY_DIR}/sdl2"
        URL "https://github.com/libsdl-org/SDL/releases/download/release-2.32.10/SDL2-2.32.10.zip"
        URL_HASH SHA256=12b2dc2eb8f2836100a7916b5d394a0c82f1f7e32693f95f98305403af242f08
        TLS_VERIFY ON
        PATCH_COMMAND ${CMAKE_COMMAND} "-DSDL2_SOURCE_DIR=<SOURCE_DIR>" -P "${sdl2_patch}"
        CMAKE_ARGS
                "-DCMAKE_RUNTIME_OUTPUT_DIRECTORY_RELEASE=<BINARY_DIR>/bin"
                -DCMAKE_BUILD_TYPE=Release
                -DSDL_SHARED=ON
                -DSDL_STATIC=OFF
                -DSDL_TEST=OFF
                -DSDL2_DISABLE_SDL2MAIN=ON
                -DSDL_FORCE_STATIC_VCRT=ON
        BUILD_COMMAND ${CMAKE_COMMAND} --build <BINARY_DIR> --config Release --target SDL2
        BUILD_BYPRODUCTS "<BINARY_DIR>/bin/SDL2.dll"
        INSTALL_COMMAND ""
        EXCLUDE_FROM_ALL TRUE)

# Extract a clean copy of SDL before applying a revised patch.
ExternalProject_Add_StepDependencies(nextclient-sdl2 download "${sdl2_patch}")

ExternalProject_Get_Property(nextclient-sdl2 BINARY_DIR SOURCE_DIR)
set(NEXTCLIENT_INSTALL_SDL2_SOURCE "${BINARY_DIR}/bin/SDL2.dll")
set(NEXTCLIENT_INSTALL_SDL2_LICENSE "${SOURCE_DIR}/LICENSE.txt")
