set(CMAKE_TLS_VERIFY 0)
include(FetchContent)

FetchContent_Declare(
    googletest
    URL https://github.com/google/googletest/archive/refs/tags/v1.14.0.zip
    TLS_VERIFY FALSE
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)

set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

add_executable(support_tests test_support.cpp)

target_link_libraries(support_tests PRIVATE
    support_core
    gtest_main
)

if(MSVC)
    target_compile_options(support_tests PRIVATE /W4)
else()
    target_compile_options(support_tests PRIVATE -Wall -Wextra -Wpedantic)
endif()

include(GoogleTest)
gtest_discover_tests(support_tests)
