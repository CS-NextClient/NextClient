find_package(GTest CONFIG REQUIRED)
include(GoogleTest)

add_executable(connect-link-launcher-tests
        ConnectLinkLauncherTests.cpp
        ../src/next_launcher/CommandLine.cpp
        ../src/next_launcher/ConnectSession.cpp
)
target_include_directories(connect-link-launcher-tests PRIVATE ../src/next_launcher)
target_link_libraries(connect-link-launcher-tests PRIVATE
        GTest::gtest_main
        connect_link::connect_link
        hl1_source_sdk::hl1_source_sdk
        goldsrc::abi
        ncl_utils::ncl_utils
)
gtest_discover_tests(connect-link-launcher-tests)

if (CMAKE_SYSTEM_NAME STREQUAL "Linux")
    add_test(NAME linux-launcher-runtime COMMAND bash "${CMAKE_CURRENT_SOURCE_DIR}/linux_launcher_test.sh")

    target_sources(connect-link-launcher-tests PRIVATE
            ConnectLinkLaunchTests.cpp
            ../src/next_launcher/url_protocol_linux.cpp
    )
    add_executable(launcher-instance-tests
            LauncherInstanceLinuxTests.cpp
            ../src/next_launcher/LauncherInstanceLinux.cpp
    )
    target_include_directories(launcher-instance-tests PRIVATE ../src/next_launcher)
    target_link_libraries(launcher-instance-tests PRIVATE GTest::gtest)
    gtest_discover_tests(launcher-instance-tests)
    return()
endif ()

add_compile_definitions(
        # windows
        _WIN32
        WIN32
        _WIN32_WINNT=0x0600
        WINVER=0x0600
        NOMINMAX
        _UNICODE
        WIN32_LEAN_AND_MEAN
        #easyloggingpp options
        ELPP_WINSOCK2
        ELPP_THREAD_SAFE
        ELPP_DISABLE_DEFAULT_CRASH_HANDLING
        ELPP_DEFAULT_LOGGER="updater-tests"
        ELPP_DEFAULT_LOG_FILE="updater-tests.log"
)

add_compile_options(
        /GR- # disable rtti to reduce the library size
        /WX  # treat all warnings as error
)

if (NEXT_LAUNCHER_ENABLE_UPDATER)
    add_subdirectory(updater)
endif ()

if (WIN32)
    add_executable(launcher-instance-tests
            LauncherInstanceWindowsTests.cpp
            ../src/next_launcher/LauncherInstanceWindows.cpp
    )
    target_include_directories(launcher-instance-tests PRIVATE ../src/next_launcher)
    target_link_libraries(launcher-instance-tests PRIVATE advapi32)
    add_test(NAME launcher-instance-handoff COMMAND launcher-instance-tests)
endif ()
