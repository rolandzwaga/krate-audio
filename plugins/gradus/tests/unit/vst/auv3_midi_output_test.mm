// ==============================================================================
// AUv3: the notes of Gradus reach the host (Gradus audit GRA-F201)
// ==============================================================================
// macOS with Xcode only (tests/CMakeLists.txt). The SDK's AUv3Wrapper never read the processor's output events, so no
// AUv3 host got a note. Here the wrapper runs in this process, with Gradus's own factory (entry.cpp), and a host's MIDI
// output block records what arrives. tools/check-auv3-midi-output.js checks the same code on every OS.
// ==============================================================================

#import <AVFoundation/AVFoundation.h>
#import <AudioToolbox/AudioToolbox.h>
#import <Foundation/Foundation.h>

#import "public.sdk/source/vst/auv3wrapper/Shared/AUv3Wrapper.h"

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

// validateChannelConfig compares the busses with SupportedNumChannels of the app's Info.plist. A test program has none.
@interface AUv3Wrapper (ValidateForTest)
- (BOOL)validateChannelConfig;
@end

@interface GradusAUv3UnderTest : AUv3Wrapper
@end

@implementation GradusAUv3UnderTest
- (BOOL)validateChannelConfig
{
    return YES;
}
@end

namespace {

constexpr AUAudioFrameCount kAuv3Block = 512;
constexpr double kAuv3Rate = 44100.0;  // the rate the wrapper starts with

struct Auv3Message {
    AUEventSampleTime time;
    std::array<std::uint8_t, 3> bytes;
};

/// A stereo AudioBufferList over two buffers of one block.
struct Auv3Output {
    std::array<std::vector<float>, 2> samples{std::vector<float>(kAuv3Block), std::vector<float>(kAuv3Block)};
    alignas(AudioBufferList) std::array<std::byte, sizeof(AudioBufferList) + sizeof(AudioBuffer)> storage{};

    AudioBufferList* list()
    {
        auto* buffers = reinterpret_cast<AudioBufferList*>(storage.data());
        buffers->mNumberBuffers = 2;
        for (std::size_t i = 0; i < samples.size(); ++i) {
            buffers->mBuffers[i].mNumberChannels = 1;
            buffers->mBuffers[i].mDataByteSize = static_cast<UInt32>(kAuv3Block * sizeof(float));
            buffers->mBuffers[i].mData = samples[i].data();
        }
        return buffers;
    }
};

}  // namespace

TEST_CASE("AUv3: a held note reaches the host's MIDI output block", "[gradus][auv3]")
{
    AudioComponentDescription description{};
    description.componentType = kAudioUnitType_MusicDevice;
    description.componentSubType = 'Grad';
    description.componentManufacturer = 'KrAt';
    [AUAudioUnit registerSubclass:[GradusAUv3UnderTest class]
           asComponentDescription:description
                             name:@"Krate Audio: Gradus (test)"
                          version:1];
    NSError* error = nil;
    GradusAUv3UnderTest* unit = [[GradusAUv3UnderTest alloc] initWithComponentDescription:description options:0 error:&error];
    REQUIRE(unit != nil);
    REQUIRE(unit.outputBusses.count == 1);

    CHECK(unit.MIDIOutputNames.count == 1);

    std::vector<Auv3Message> received;
    std::vector<Auv3Message>* const messages = &received;
    unit.MIDIOutputEventBlock = ^OSStatus(AUEventSampleTime time, std::uint8_t /*cable*/, NSInteger length,
                                          const std::uint8_t* bytes) {
        if (length == 3) messages->push_back({time, {bytes[0], bytes[1], bytes[2]}});
        return noErr;
    };
    [unit enableMPESupport:NO];  // a plain keyboard on channel 1
    unit.maximumFramesToRender = kAuv3Block;
    REQUIRE([unit allocateRenderResourcesAndReturnError:&error]);

    const AUScheduleMIDIEventBlock schedule = unit.scheduleMIDIEventBlock;
    const AURenderBlock render = unit.renderBlock;
    REQUIRE(schedule != nil);
    REQUIRE(render != nil);
    const std::array<std::uint8_t, 3> noteOn{0x90, 60, 100};
    schedule(AUEventSampleTimeImmediate, 0, 3, noteOn.data());

    Auv3Output output;
    AudioTimeStamp timestamp{};
    timestamp.mFlags = kAudioTimeStampSampleTimeValid;
    const int blocks = static_cast<int>(kAuv3Rate) / static_cast<int>(kAuv3Block);
    bool rendered = true;
    for (int i = 0; i < blocks; ++i) {
        AudioUnitRenderActionFlags flags = 0;
        rendered = rendered && render(&flags, &timestamp, kAuv3Block, 0, output.list(), nil) == noErr;
        timestamp.mSampleTime += kAuv3Block;
    }
    CHECK(rendered);

    int ons = 0;
    int offs = 0;
    bool timesInRange = true;
    for (const Auv3Message& m : received) {
        if (m.bytes[1] != 60) continue;
        if (m.bytes[0] == 0x90) ++ons;
        if (m.bytes[0] == 0x80) ++offs;
        timesInRange = timesInRange && m.time >= 0 && m.time < static_cast<AUEventSampleTime>(blocks) * kAuv3Block;
    }
    INFO("messages: " << received.size());
    CHECK(ons >= 1);
    CHECK(offs >= 1);
    CHECK(timesInRange);

    [unit deallocateRenderResources];
}
