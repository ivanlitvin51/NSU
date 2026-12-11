add_executable(support_app main.cpp)

target_link_libraries(support_app PRIVATE support_core)

if(MSVC)
    target_compile_options(support_app PRIVATE /W4)
else()
    target_compile_options(support_app PRIVATE -Wall -Wextra -Wpedantic)
endif()
