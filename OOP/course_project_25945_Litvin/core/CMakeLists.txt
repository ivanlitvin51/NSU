add_library(support_core STATIC
    Models.cpp
    Strategy.cpp
    SupportSystem.cpp
)

target_include_directories(support_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)

if(MSVC)
    target_compile_options(support_core PRIVATE /W4)
else()
    target_compile_options(support_core PRIVATE -Wall -Wextra -Wpedantic)
endif()
