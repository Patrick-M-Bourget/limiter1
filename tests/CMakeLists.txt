FetchContent_Declare(Catch2
    GIT_REPOSITORY https://github.com/catchorg/Catch2.git
    GIT_TAG v3.16.1
    GIT_SHALLOW TRUE
    SYSTEM)
FetchContent_MakeAvailable(Catch2)
add_compile_options(${limiter1_compile_options})

include(Catch)

# One source per line, sorted, so tickets adding tests in parallel merge cleanly.
add_executable(limiter1_engine_tests
    engine/LimitingTest.cpp
    engine/NonFiniteInputTest.cpp
    engine/OutputGainTest.cpp
    engine/RealtimeSafetyTest.cpp
    engine/TailAndLatencyTest.cpp
)
# plugkit::test_support's AllocationGuard replaces operator new and delete in this executable.
target_link_libraries(limiter1_engine_tests PRIVATE limiter1::engine plugkit::dsp plugkit::test_support Catch2::Catch2WithMain)
catch_discover_tests(limiter1_engine_tests ADD_TAGS_AS_LABELS)

# The Engine is plain C++: no source of it includes JUCE, and its target links nothing of JUCE's.
add_test(NAME engine_has_no_juce
    COMMAND ${CMAKE_COMMAND} "-DENGINE_DIR=${PROJECT_SOURCE_DIR}/engine"
        "-DLINKS=$<TARGET_PROPERTY:limiter1_engine,LINK_LIBRARIES>;$<TARGET_PROPERTY:limiter1_engine,INTERFACE_LINK_LIBRARIES>"
        -P ${CMAKE_CURRENT_SOURCE_DIR}/engine/NoJuce.cmake)

# On macOS each plugin bundle's signature seals everything in it, moduleinfo.json included, or hosts such as Live
# refuse to load it (plugin/CMakeLists.txt signs the bundle last).
if(LIMITER1_BUILD_PLUGIN AND APPLE)
    foreach(format VST3 AU AAX Standalone CLAP)
        if(TARGET limiter1_${format})
            add_test(NAME "The ${format} bundle's signature seals its contents"
                COMMAND codesign --verify --strict "$<TARGET_BUNDLE_DIR:limiter1_${format}>")
        endif()
    endforeach()
endif()

if(LIMITER1_BUILD_PLUGIN)
    # Host-level checks drive the Plugin Shell the way a host does. One source per line, as above.
    add_executable(limiter1_plugin_tests
        plugin/BodyTest.cpp
        plugin/EditorTest.cpp
        plugin/FactoryPresetsTest.cpp
        plugin/ParametersTest.cpp
        plugin/StateTest.cpp
        plugin/TailAndLatencyTest.cpp
    )
    # plugkit-ui's headers, not its sources, which compile into the plugin target alone.
    target_include_directories(limiter1_plugin_tests PRIVATE
        ${PROJECT_SOURCE_DIR}/plugin
        $<TARGET_PROPERTY:limiter1,INCLUDE_DIRECTORIES>
        $<TARGET_PROPERTY:plugkit-ui,INTERFACE_INCLUDE_DIRECTORIES>)
    target_compile_definitions(limiter1_plugin_tests PRIVATE $<TARGET_PROPERTY:limiter1,COMPILE_DEFINITIONS>)
    # The Factory folder, so a test can check every file in it is bundled.
    target_compile_definitions(limiter1_plugin_tests PRIVATE LIMITER1_FACTORY_PRESETS="${PROJECT_SOURCE_DIR}/presets/factory")
    target_link_libraries(limiter1_plugin_tests PRIVATE limiter1 limiter1::engine plugkit::editor_harness Catch2::Catch2WithMain)
    # The editor harness reads LIMITER1_SCREENS, where check.sh screens writes the snapshots (plugkit's README.md,
    # "Linking plugkit-ui").
    target_compile_definitions(limiter1_plugin_tests PRIVATE PLUGKIT_HARNESS_VAR_PREFIX="LIMITER1_")
    # The tests compare samples and values exactly, on purpose. Set on the sources, whose options come after the
    # -Wfloat-equal JUCE's recommended warnings bring in through the plugin target.
    get_target_property(limiter1_plugin_test_sources limiter1_plugin_tests SOURCES)
    set_property(SOURCE ${limiter1_plugin_test_sources} APPEND PROPERTY COMPILE_OPTIONS
        $<$<CXX_COMPILER_ID:AppleClang,Clang>:-Wno-float-equal>)
    catch_discover_tests(limiter1_plugin_tests)

    # Every parameter's text reads back through the CLAP, as a host converts it (plugkit's README.md, "Building a
    # plugin").
    plugkit_add_clap_text_test(limiter1)

    # Hosts the built plugin through its VST3 or AU wrapper (the check harness's validate stage, which runs it by
    # this name).
    juce_add_console_app(limiter1_sidechain_routing_check PRODUCT_NAME "limiter1_sidechain_routing_check")
    target_sources(limiter1_sidechain_routing_check PRIVATE host/LayoutCheck.cpp)
    target_compile_definitions(limiter1_sidechain_routing_check PRIVATE
        JUCE_PLUGINHOST_VST3=1 JUCE_PLUGINHOST_AU=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
    target_link_libraries(limiter1_sidechain_routing_check PRIVATE juce::juce_audio_processors juce::juce_recommended_config_flags)
    if(APPLE)
        target_link_libraries(limiter1_sidechain_routing_check PRIVATE "-framework CoreAudioKit")
    endif()
endif()
