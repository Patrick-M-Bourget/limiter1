# The DSP Engine: plain C++. It includes and links nothing of JUCE's (tests/CMakeLists.txt checks it).
add_compile_options(${limiter1_compile_options})
add_library(limiter1_engine STATIC
    src/Engine.cpp
)
add_library(limiter1::engine ALIAS limiter1_engine)

target_include_directories(limiter1_engine PUBLIC include PRIVATE src)
target_compile_features(limiter1_engine PUBLIC cxx_std_20)
# plugkit's shared Engine pieces: the Smoother, the run grid, subnormal flushing, the settings hand-off and the
# units. Public, as a plugin's Engine headers usually read plugkit's types.
target_link_libraries(limiter1_engine PUBLIC plugkit::dsp)

if(MSVC)
    target_compile_options(limiter1_engine PRIVATE /W4)
else()
    target_compile_options(limiter1_engine PRIVATE -Wall -Wextra -Wpedantic -Wshadow -Wconversion)
endif()
