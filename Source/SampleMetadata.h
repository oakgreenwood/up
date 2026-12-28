#pragma once

#include <juce_core/juce_core.h>
#include "BinaryData.h"

// One continuous region, either attack or sustain
struct ZoneInfo
{
    double startSec = 0.0;
    double endSec   = 0.0;
    bool   isAttack = false;  // true = "attack", false = "sustain"
};

// Metadata for a sample: zones parsed from your JSON
struct SampleMetadata
{
    juce::String name;
    double sampleRate = 48000.0;
    double lengthSec  = 0.0;
    bool hasTransientJson = false;
    bool warp = false;
    bool loop = false;
    double originalBpm = 0.0; // 0 when the JSON does not supply a BPM.
    bool ignoreTransientShaper = false;
    std::vector<double> transients;

    bool hasTransients() const noexcept { return !transients.empty(); }
};

// Given a BinaryData WAV resource name and its original source filename,
// load metadata for the exact WAV stem, or use shared group metadata for
// the sample's direction (e.g. "26_v1_n1_u.wav" -> "26_u.transients.json").
std::unique_ptr<SampleMetadata> loadMetadataForResource(const juce::String& wavResourceName,
                                                        const juce::String& wavOriginalFilename);
