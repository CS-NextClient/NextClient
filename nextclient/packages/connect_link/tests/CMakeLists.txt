find_package(GTest CONFIG REQUIRED)
include(GoogleTest)

add_executable(connect-link-tests ConnectLinkTests.cpp)
target_link_libraries(connect-link-tests PRIVATE GTest::gtest_main connect_link::connect_link)

if (WIN32)
    target_sources(connect-link-tests PRIVATE ConnectIpcTests.cpp)
elseif (CMAKE_SYSTEM_NAME STREQUAL "Linux")
    find_package(Threads REQUIRED)
    target_sources(connect-link-tests PRIVATE ConnectIpcLinuxTests.cpp)
    target_link_libraries(connect-link-tests PRIVATE Threads::Threads)
endif ()

gtest_discover_tests(connect-link-tests)
