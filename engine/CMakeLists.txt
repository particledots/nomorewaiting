# The No More Waiting audio engine. Plain C++17, no JUCE, no plugin code.
# Later plugins can reuse this folder (the one-bit delay chip and its breakdowns, the ring of three with its limits, the slow-light movement).

add_library(nomorewaiting_engine STATIC
    src/Engine.cpp
    src/Resampling.cpp
)

target_include_directories(nomorewaiting_engine PUBLIC include)
target_compile_features(nomorewaiting_engine PUBLIC cxx_std_17)

if(NOMOREWAITING_BUILD_TESTS)
    add_executable(nomorewaiting_engine_test tests/engine_test.cpp)
    target_link_libraries(nomorewaiting_engine_test PRIVATE nomorewaiting_engine)
    add_test(NAME engine COMMAND nomorewaiting_engine_test)
endif()
