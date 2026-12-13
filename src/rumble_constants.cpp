// Out-of-class definitions for every static constexpr data member of the
// RUMBLE DSP classes.
//
// Rack plugins are built as C++11. In C++11 a static constexpr data member
// that is odr-used (bound to a reference, e.g. std::min/std::max, or an array
// indexed at run time) needs exactly one definition outside the class, or the
// link fails with "undefined reference". Since C++17 these members are
// implicitly inline and the definitions below are redundant but harmless.
//
// The values stay in the headers; this file only provides storage.
// When adding a static constexpr member to a class, add its definition here.

#include "rumble_clipper.hpp"
#include "rumble_color.hpp"
#include "rumble_compressor.hpp"
#include "rumble_dsp.hpp"
#include "rumble_duck.hpp"
#include "rumble_low_mono.hpp"
#include "rumble_reverb.hpp"
#include "rumble_saturation.hpp"
#include "rumble_space_wet.hpp"

namespace bruer {

// rumble_dsp.hpp
constexpr float RumbleTapEngine::kInitialBpm;
constexpr float RumbleTapEngine::kMinBpm;
constexpr float RumbleTapEngine::kMaxBpm;
constexpr unsigned RumbleTapEngine::kDefaultClockMultiplier;
constexpr float RumbleTapEngine::kTempoFilterSeconds;
constexpr float RumbleTapEngine::kDelayGlideSeconds;
constexpr float RumbleTapEngine::kLevelSmoothingSeconds;
constexpr unsigned RumbleTapEngine::kMaxTapPulses;

// rumble_reverb.hpp
constexpr float StereoReverb::kMinT60Seconds;
constexpr float StereoReverb::kMaxT60Seconds;
constexpr float StereoReverb::kDampingAtMinSpaceHz;
constexpr float StereoReverb::kDampingAtMaxSpaceHz;
constexpr float StereoReverb::kMinDiffusion;
constexpr float StereoReverb::kMaxDiffusion;
constexpr float StereoReverb::kWetOutputGain;
constexpr float StereoReverb::kSpaceSmoothingSeconds;
constexpr float StereoReverb::kControlRateHz;
constexpr float StereoReverb::kT60SmoothingSeconds;
constexpr float StereoReverb::kDampingSmoothingSeconds;
constexpr float StereoReverb::kFeedbackSmoothingSeconds;
constexpr float StereoReverb::kDiffusionSmoothingSeconds;
constexpr float StereoReverb::kMinModulationDepthSeconds;
constexpr float StereoReverb::kMaxModulationDepthSeconds;
constexpr float StereoReverb::kModulationDepthSmoothingSeconds;
constexpr float StereoReverb::kModulationSmoothingSeconds;
constexpr float StereoReverb::kMaxSampleRate;
constexpr unsigned StereoReverb::kLineCount;
constexpr float StereoReverb::kPi;
constexpr float StereoReverb::kLn1000;
constexpr float StereoReverb::kInvSqrt8;
constexpr unsigned StereoReverb::kDiffuserCount;
constexpr float StereoReverb::kTwoPi;
constexpr float StereoReverb::kLineSeconds[StereoReverb::kLineCount];
constexpr float StereoReverb::kDiffuserSeconds[StereoReverb::kDiffuserCount];
constexpr float StereoReverb::kModulationFrequenciesHz[StereoReverb::kLineCount];
constexpr float StereoReverb::kInitialModulationPhases[StereoReverb::kLineCount];

// rumble_low_mono.hpp
constexpr float StereoLowMono::kCutoffHz;
constexpr unsigned StereoLowMono::kSectionCount;
constexpr float StereoLowMono::kFeedback[StereoLowMono::kSectionCount];
constexpr float StereoLowMono::kPi;

// rumble_color.hpp
constexpr float StereoLowPass4Pole::kMinCutoffHz;
constexpr float StereoLowPass4Pole::kMaxCutoffHz;
constexpr float StereoLowPass4Pole::kControlRateHz;
constexpr float StereoLowPass4Pole::kControlSmoothingSeconds;
constexpr float StereoLowPass4Pole::kCoefficientSmoothingSeconds;
constexpr unsigned StereoLowPass4Pole::kSectionCount;
constexpr unsigned StereoLowPass4Pole::kChannelCount;
constexpr float StereoLowPass4Pole::kPi;
constexpr float StereoLowPass4Pole::kFeedback[StereoLowPass4Pole::kSectionCount];

// rumble_duck.hpp
constexpr float StereoDuck::kMinBeatRatio;
constexpr float StereoDuck::kMaxBeatRatio;
constexpr float StereoDuck::kDefaultBeatRatio;
constexpr float StereoDuck::kDefaultControl;
constexpr float StereoDuck::kProvisionalBeatSeconds;
constexpr float StereoDuck::kAttack95Seconds;
constexpr float StereoDuck::kAbsoluteThreshold;
constexpr float StereoDuck::kAbsoluteHysteresis;
constexpr float StereoDuck::kNoiseThresholdRatio;
constexpr float StereoDuck::kHysteresisRatio;
constexpr float StereoDuck::kOnsetRatio;
constexpr float StereoDuck::kOnsetDifferenceRatio;
constexpr float StereoDuck::kT95Divisor;

// rumble_clipper.hpp
constexpr unsigned StereoLinkedClipper4x::kOversampling;
constexpr unsigned StereoLinkedClipper4x::kFirTaps;
constexpr unsigned StereoLinkedClipper4x::kLatencySamples;
constexpr float StereoLinkedClipper4x::kMaxDriveDb;
constexpr float StereoLinkedClipper4x::kCeilingDbfs;
constexpr float StereoLinkedClipper4x::kCeilingVolts;
constexpr float StereoLinkedClipper4x::kDriveSmoothingSeconds;
constexpr float StereoLinkedClipper4x::kBypassCrossfadeSeconds;
constexpr float StereoLinkedClipper4x::kControlRateHz;
constexpr float StereoLinkedClipper4x::kPi;
constexpr float StereoLinkedClipper4x::kCutoffCyclesPerHighRateSample;

// rumble_compressor.hpp
constexpr float StereoLinkedCompressor::kMinThresholdDbfs;
constexpr float StereoLinkedCompressor::kMaxThresholdDbfs;
constexpr float StereoLinkedCompressor::kDefaultThresholdDbfs;
constexpr float StereoLinkedCompressor::kDefaultThresholdControl;
constexpr float StereoLinkedCompressor::kRatio;
constexpr float StereoLinkedCompressor::kAttackSeconds;
constexpr float StereoLinkedCompressor::kReleaseSeconds;
constexpr float StereoLinkedCompressor::kKneeWidthDb;
constexpr float StereoLinkedCompressor::kMakeupGainDb;
constexpr float StereoLinkedCompressor::kReferencePeakVolts;
constexpr float StereoLinkedCompressor::kThresholdSmoothingSeconds;

// rumble_saturation.hpp
constexpr float StereoSoftSaturator::kBaseDrivePerVolt;
constexpr float StereoSoftSaturator::kSpaceDriveCompensation;
constexpr float StereoSoftSaturator::kMakeupGain;

// rumble_space_wet.hpp
constexpr float StereoSpaceWetLevel::kFullWetSpace;
constexpr float StereoSpaceWetLevel::kMaxSpace;
constexpr float StereoSpaceWetLevel::kSmoothingSeconds;
constexpr float StereoSpaceWetLevel::kCvRangeVolts;
constexpr float StereoSpaceWetLevel::kZeroSnapThreshold;
constexpr float StereoSpaceWetLevel::kFullWetSnapThreshold;

} // namespace bruer
