// Exercise the AU in-process without installing it or touching the host registry.
#include <AudioToolbox/AudioToolbox.h>
#include <CoreFoundation/CoreFoundation.h>

#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {
void require(bool condition, const char* operation) {
  if (!condition) {
    std::fprintf(stderr, "AU host test: %s failed\n", operation);
    std::exit(1);
  }
}

void check(OSStatus status, const char* operation) {
  if (status != noErr) {
    std::fprintf(stderr, "AU host test: %s (%d)\n", operation, int(status));
    std::exit(1);
  }
}

void restoreState(AudioUnit unit, CFPropertyListRef state) {
  check(AudioUnitSetProperty(unit, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &state, sizeof(state)),
        "restore saved state");
}
void checkPreset(AudioUnit unit, SInt32 number, CFStringRef name) {
  AUPreset preset{};
  UInt32 size = sizeof(preset);
  check(AudioUnitGetProperty(unit, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0,
                             &preset, &size), "read present preset");
  require(preset.presetNumber == number && preset.presetName &&
          CFEqual(preset.presetName, name), "retain present preset name and number");
  CFRelease(preset.presetName);
}
} // namespace

int main(int argc, char** argv) {
  require(argc == 2, "provide the Krose.component bundle path");
  CFURLRef url = CFURLCreateFromFileSystemRepresentation(
      nullptr, reinterpret_cast<const UInt8*>(argv[1]), std::strlen(argv[1]), true);
  auto bundle = url ? CFBundleCreate(nullptr, url) : nullptr;
  require(bundle && CFBundleLoadExecutable(bundle), "load AU bundle");
  CFRelease(url);
  auto factory = reinterpret_cast<AudioComponentFactoryFunction>(
      CFBundleGetFunctionPointerForName(bundle, CFSTR("Krose_Factory")));
  require(factory, "resolve AU factory");
  AudioComponentDescription description{kAudioUnitType_MusicDevice, 'SeG1', 'LocI', 0, 0};
  auto component = AudioComponentRegister(&description, CFSTR("maincore: Krose"), 0, factory);
  require(component, "register AU in test process");

  AudioUnit unit = nullptr;
  check(AudioComponentInstanceNew(component, &unit), "instantiate instrument");
  constexpr UInt32 frames = 128;
  AudioStreamBasicDescription format{48000., kAudioFormatLinearPCM,
      kAudioFormatFlagsNativeFloatPacked | kAudioFormatFlagIsNonInterleaved,
      sizeof(float), 1, sizeof(float), 2, 32, 0};
  check(AudioUnitSetProperty(unit, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Output, 0,
                             &format, sizeof(format)), "set stereo output format");
  check(AudioUnitSetProperty(unit, kAudioUnitProperty_MaximumFramesPerSlice, kAudioUnitScope_Global,
                             0, &frames, sizeof(frames)), "set maximum block size");
  check(AudioUnitInitialize(unit), "initialize audio");

  AudioUnitCocoaViewInfo view{};
  UInt32 size = sizeof(view);
  check(AudioUnitGetProperty(unit, kAudioUnitProperty_CocoaUI, kAudioUnitScope_Global, 0,
                             &view, &size), "query native editor");
  require(view.mCocoaAUViewBundleLocation && view.mCocoaAUViewClass[0] &&
          CFEqual(view.mCocoaAUViewClass[0], CFSTR("Krose_View")), "select native editor factory");
  CFRelease(view.mCocoaAUViewBundleLocation);
  CFRelease(view.mCocoaAUViewClass[0]);

  constexpr AudioUnitParameterID output = 1;
  check(AudioUnitSetParameter(unit, output, kAudioUnitScope_Global, 0, -9.f, 0), "set output gain");
  auto name = CFSTR("夜のピアノ — Larger custom preset names should round-trip without truncation");
  auto mutableName = CFStringCreateMutableCopy(nullptr, 0, name);
  const AUPreset namedPreset{-7, mutableName};
  check(AudioUnitSetProperty(unit, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0,
                             &namedPreset, sizeof(namedPreset)), "name current state");
  CFStringAppend(mutableName, CFSTR(" (changed by host)"));
  CFRelease(mutableName);
  checkPreset(unit, -7, name);

  CFPropertyListRef state = nullptr;
  size = sizeof(state);
  check(AudioUnitGetProperty(unit, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0,
                             &state, &size), "save project state");
  require(state && CFGetTypeID(state) == CFDictionaryGetTypeID(), "receive AU state dictionary");
  auto savedName = CFDictionaryGetValue(static_cast<CFDictionaryRef>(state), CFSTR(kAUPresetNameKey));
  require(savedName && CFEqual(savedName, name), "write preset name to saved state");
  AudioUnit restored = nullptr;
  check(AudioComponentInstanceNew(component, &restored), "open a fresh instrument");
  restoreState(restored, state);
  checkPreset(restored, -1, name);
  const AUPreset factoryPreset{0, nullptr};
  check(AudioUnitSetProperty(restored, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0,
                             &factoryPreset, sizeof(factoryPreset)), "select a factory preset");
  AUPreset factorySelection{};
  size = sizeof(factorySelection);
  check(AudioUnitGetProperty(restored, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0,
                             &factorySelection, &size), "read factory selection");
  require(factorySelection.presetNumber == 0 && factorySelection.presetName &&
          !CFEqual(factorySelection.presetName, name), "return to factory preset name");
  CFRelease(factorySelection.presetName);
  check(AudioComponentInstanceDispose(restored), "dispose restored instrument");
  check(AudioUnitSetParameter(unit, output, kAudioUnitScope_Global, 0, -18.f, 0), "change output gain");
  restoreState(unit, state);
  AudioUnitParameterValue gain = 0.;
  check(AudioUnitGetParameter(unit, output, kAudioUnitScope_Global, 0, &gain), "read restored gain");
  require(std::abs(gain + 9.f) < .001f, "restore parameter data");
  auto invalidState = CFDictionaryCreateMutableCopy(nullptr, 0, static_cast<CFDictionaryRef>(state));
  const UInt8 invalidByte = 0;
  auto invalidData = CFDataCreate(nullptr, &invalidByte, 1);
  CFDictionarySetValue(invalidState, CFSTR(kAUPresetDataKey), invalidData);
  CFDictionarySetValue(invalidState, CFSTR(kAUPresetNameKey), CFSTR("Invalid preset"));
  const OSStatus invalidStatus = AudioUnitSetProperty(unit, kAudioUnitProperty_ClassInfo,
      kAudioUnitScope_Global, 0, &invalidState, sizeof(invalidState));
  require(invalidStatus == kAudioUnitErr_InvalidPropertyValue, "reject malformed state");
  checkPreset(unit, -1, name);
  CFRelease(invalidData);
  CFRelease(invalidState);
  restoreState(unit, state);
  CFRelease(state);

  struct StereoBuffers {
    UInt32 count;
    AudioBuffer buffers[2];
  };
  std::array<std::array<float, frames>, 2> samples{};
  AudioTimeStamp timestamp{};
  timestamp.mFlags = kAudioTimeStampSampleTimeValid;
  check(MusicDeviceMIDIEvent(unit, 0x90, 60, 100, 32), "send MIDI note with sample offset");
  float peak = 0.;
  for (int block = 0; block < 128; ++block) {
    StereoBuffers buffers{2, {{1, sizeof(samples[0]), samples[0].data()},
                              {1, sizeof(samples[1]), samples[1].data()}}};
    AudioUnitRenderActionFlags flags = 0;
    timestamp.mSampleTime = block * frames;
    check(AudioUnitRender(unit, &flags, &timestamp, 0, frames,
                          reinterpret_cast<AudioBufferList*>(&buffers)), "render MIDI instrument");
    for (const auto& channel : samples)
      for (UInt32 i = 0; i < frames; ++i) {
        const float sample = channel[i];
        require(std::isfinite(sample), "render finite audio");
        if (block == 0 && i < 32)
          require(std::abs(sample) < 1e-6f, "respect MIDI note offset");
        peak = std::fmax(peak, std::abs(sample));
      }
  }
  require(peak > .001f, "render audible samples");
  check(MusicDeviceMIDIEvent(unit, 0x80, 60, 0, 0), "release note");
  check(AudioUnitUninitialize(unit), "stop audio");
  check(AudioComponentInstanceDispose(unit), "dispose instrument");
  CFRelease(bundle);
  std::puts("PASS AU factory, editor metadata, named preset restore, and sample-offset MIDI rendering");
}
