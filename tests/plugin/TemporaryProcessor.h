#pragma once

// The plugin with its per-user settings and User Presets in a temporary folder of its own, deleted after it: what
// every test opens, so no test writes the user's own.

#include "PluginProcessor.h"

#include <catch2/catch_test_macros.hpp>

namespace host
{

struct TemporaryFolder
{
    juce::File folder = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("limiter1-test-" + juce::Uuid().toString());
    TemporaryFolder() { REQUIRE (folder.createDirectory()); }
    ~TemporaryFolder() { folder.deleteRecursively(); }
};

// The folder first, so it is made before the processor and deleted after it.
struct TemporaryProcessor : private TemporaryFolder, public limiter1::PluginProcessor
{
    TemporaryProcessor() : limiter1::PluginProcessor (folder.getChildFile ("limiter1.settings"), folder.getChildFile ("Presets")) {}
};

} // namespace host
