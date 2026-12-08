set(TARGET_NAME "next_launcher")
set(OUTPUT_NAME "cstrike")

find_package(ZLIB REQUIRED)
find_package(CURL REQUIRED)
find_package(OpenGL REQUIRED)
find_package(SDL2 REQUIRED)
find_package(magic_enum CONFIG REQUIRED)

file(GLOB_RECURSE LAUNCHER_SOURCES
        LIST_DIRECTORIES FALSE
        "*.cpp"
        "*.hpp"
        "*.h"
        "resources.rc"
        "app.manifest"
)

if (WIN32)
    list(FILTER LAUNCHER_SOURCES EXCLUDE REGEX "/(url_protocol_linux|LauncherInstanceLinux)\\.cpp$")
else ()
    list(FILTER LAUNCHER_SOURCES EXCLUDE REGEX "/(taskbar_icon\\.(cpp|h)|url_protocol_windows\\.cpp|LauncherInstanceWindows\\.cpp)$")
endif ()

add_executable(${TARGET_NAME} WIN32
        ${LAUNCHER_SOURCES}
)

target_include_directories(${TARGET_NAME} PRIVATE
        ${NEXT_LAUNCHER_SOURCE_DIR}/include
)

target_link_libraries(${TARGET_NAME} PRIVATE
        NextClient::profiling
        SDL2::SDL2
        nitro_api::nitro_api
        NextClient::client_mini
        NextClient::engine_mini
        NextClient::gameui
        NextClient::steam_api_proxy
        data_encoding::data_encoding
        ncl_utils::ncl_utils
        next_launcher::utils
        magic_enum::magic_enum
        easyloggingpp::easyloggingpp
        TaskCoro::TaskCoro
        cpr::cpr
        CURL::libcurl
        ZLIB::ZLIB
        connect_link::connect_link
)

if (WIN32)
    target_compile_definitions(${TARGET_NAME} PRIVATE ELPP_NO_DEFAULT_LOG_FILE)
    target_link_libraries(${TARGET_NAME} PRIVATE
            Dbghelp.lib
            delayimp
    )
    target_link_options(${TARGET_NAME} PRIVATE /DELAYLOAD:SDL2.dll)
else ()
    # Without --as-needed (the default outside Debian/Ubuntu) the exe gets a DT_NEEDED on
    # libvstdlib.so, whose InterfaceReg::s_pInterfaceRegs then preempts the registry of every
    # module dlopen'ed later, and CreateInterface stops finding the NitroApi and filesystem interfaces.
    # The version script stops the exe from exporting its own statically linked tier1 copy.
    target_link_options(${TARGET_NAME} BEFORE PRIVATE
            -Wl,--as-needed
            -Wl,--version-script=${CMAKE_CURRENT_SOURCE_DIR}/exports.ld
    )
    set_property(TARGET ${TARGET_NAME} APPEND PROPERTY LINK_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/exports.ld)
endif ()

target_compile_definitions(${TARGET_NAME} PRIVATE
        MAX_LOGFILE_SIZE=524288 #bytes
)

set_target_properties(${TARGET_NAME} PROPERTIES
        PREFIX ""
        OUTPUT_NAME ${OUTPUT_NAME}
        SUFFIX ".exe"
        PDB_NAME ${OUTPUT_NAME}
)

if (NEXT_LAUNCHER_ENABLE_UPDATER)
    target_compile_definitions(${TARGET_NAME} PRIVATE
            UPDATER_ENABLE
    )

    target_link_libraries(${TARGET_NAME} PRIVATE
            next_launcher::gui_app_core
            next_launcher::updater
            CURL::libcurl
            cpr::cpr
    )
endif ()

if (NEXT_LAUNCHER_ENABLE_SENTRY)
    find_package(ZLIB REQUIRED)
    find_package(sentry CONFIG REQUIRED)

    target_compile_definitions(${TARGET_NAME} PRIVATE
            SENTRY_ENABLE
            SENTRY_PROJECT_NAME="${NEXT_LAUNCHER_SENTRY_PROJECT_NAME}"
            SENTRY_UPLOAD_URL="${NEXT_LAUNCHER_SENTRY_UPLOAD_URL}"
            SENTRY_ENV="${NEXT_LAUNCHER_SENTRY_ENV}"
    )

    target_link_libraries(${TARGET_NAME} PRIVATE
            sentry::sentry
            ZLIB::ZLIB
    )
endif ()

if (NEXT_LAUNCHER_ENABLE_GAMEANALYTICS)
    find_package(ZLIB REQUIRED)
    find_package(CURL COMPONENTS HTTP HTTPS REQUIRED)

    target_compile_definitions(${TARGET_NAME} PRIVATE
            GAMEANALYTICS_ENABLE
            GAMEANALYTICS_GAME_KEY="${NEXT_LAUNCHER_GAMEANALYTICS_GAME_KEY}"
            GAMEANALYTICS_SECRET_KEY="${NEXT_LAUNCHER_GAMEANALYTICS_SECRET_KEY}"
    )

    set_property(TARGET GameAnalytics PROPERTY CXX_STANDARD 17)
    set_property(TARGET Sqlite PROPERTY CXX_STANDARD 17)

    target_include_directories(${TARGET_NAME} PRIVATE ${NEXT_LAUNCHER_SOURCE_DIR}/dep/gs-sdk/source)

    target_link_libraries(${TARGET_NAME} PRIVATE
            CURL::libcurl
            ZLIB::ZLIB
            GameAnalytics
            Sqlite
    )
endif ()

#-----------------------------------------------------------------
# Export library headers
#-----------------------------------------------------------------
add_library(next_launcher_export INTERFACE)
add_library(NextClient::next_launcher ALIAS next_launcher_export)

target_include_directories(next_launcher_export INTERFACE
        ${NEXT_LAUNCHER_SOURCE_DIR}/include
        ${NEXT_LAUNCHER_SOURCE_DIR}/include/next_launcher
)
