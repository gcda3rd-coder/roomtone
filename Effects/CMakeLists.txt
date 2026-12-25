# Roomtone effects: plain C++ (no JUCE), shared by the studio, the iPad app and the tests.
add_library(roomtone_fx STATIC src/Filters.cpp src/Eq6.cpp src/Crossover.cpp src/MultiComp.cpp
            src/Gate6.cpp src/Shape6.cpp src/Limiter6.cpp)
target_include_directories(roomtone_fx PUBLIC include)
target_compile_features(roomtone_fx PUBLIC cxx_std_20)
if (MSVC)
    target_compile_options(roomtone_fx PRIVATE /W4 /fp:fast)
else()
    target_compile_options(roomtone_fx PRIVATE -Wall -Wextra -O2)
endif()

add_executable(roomtone_fx_tests tests/FxTests.cpp)
target_link_libraries(roomtone_fx_tests PRIVATE roomtone_fx)
enable_testing()
add_test(NAME fx COMMAND roomtone_fx_tests)
