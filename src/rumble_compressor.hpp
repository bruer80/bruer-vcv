#pragma once

#include <algorithm>
#include <cmath>

namespace bruer {

class StereoLinkedCompressor {
public:
	struct Output {
		float left = 0.f;
		float right = 0.f;
	};

	static constexpr float kMinThresholdDbfs = -24.f;
	static constexpr float kMaxThresholdDbfs = 0.f;
	static constexpr float kDefaultThresholdDbfs = -6.f;
	static constexpr float kDefaultThresholdControl = 0.75f;
	static constexpr float kRatio = 4.f;
	static constexpr float kAttackSeconds = 0.030f;
	static constexpr float kReleaseSeconds = 0.100f;
	static constexpr float kKneeWidthDb = 6.f;
	static constexpr float kMakeupGainDb = 0.f;
	static constexpr float kReferencePeakVolts = 10.f;
	static constexpr float kThresholdSmoothingSeconds = 0.010f;

	StereoLinkedCompressor() noexcept { configureSampleRate(48000.f); }

	void configureSampleRate(float sampleRate) noexcept {
		if (!std::isfinite(sampleRate) || sampleRate < 1.f)
			sampleRate = 48000.f;
		sampleRate_ = sampleRate;
		attackCoeff_ = 1.f - std::exp(-1.f / (sampleRate_ * kAttackSeconds));
		releaseCoeff_ = 1.f - std::exp(-1.f / (sampleRate_ * kReleaseSeconds));
		thresholdSmoothingCoeff_ = 1.f - std::exp(-1.f / (sampleRate_ * kThresholdSmoothingSeconds));
		controlPeriod_ = std::max(1u, static_cast<unsigned>(std::round(sampleRate_ / 1000.f)));
		reset();
	}

	void reset() noexcept {
		detectorEnvelope_ = 0.f;
		thresholdDb_ = kDefaultThresholdDbfs;
		targetThresholdDb_ = kDefaultThresholdDbfs;
		gainReductionDb_ = 0.f;
		controlCounter_ = 0;
	}

	Output process(float left, float right, float normalizedThreshold) noexcept {
		left = std::isfinite(left) ? left : 0.f;
		right = std::isfinite(right) ? right : 0.f;
		normalizedThreshold = std::isfinite(normalizedThreshold)
			? clamp(normalizedThreshold, 0.f, 1.f) : kDefaultThresholdControl;
		if (++controlCounter_ >= controlPeriod_) {
			controlCounter_ = 0;
			targetThresholdDb_ = kMinThresholdDbfs
				+ (kMaxThresholdDbfs - kMinThresholdDbfs) * normalizedThreshold;
		}
		thresholdDb_ += (targetThresholdDb_ - thresholdDb_) * thresholdSmoothingCoeff_;

		// A single peak envelope selects one gain reduction for both channels.
		const float linkedPeak = std::max(std::fabs(left), std::fabs(right));
		const float detectorCoeff = linkedPeak > detectorEnvelope_ ? attackCoeff_ : releaseCoeff_;
		detectorEnvelope_ += (linkedPeak - detectorEnvelope_) * detectorCoeff;
		const float levelDbfs = detectorEnvelope_ > 1e-12f
			? 20.f * std::log10(detectorEnvelope_ / kReferencePeakVolts)
			: -240.f;
		gainReductionDb_ = gainReductionDbForLevel(levelDbfs, thresholdDb_);
		const float sharedGain = std::pow(10.f, gainReductionDb_ / 20.f);
		Output output;
		output.left = left * sharedGain;
		output.right = right * sharedGain;
		return output;
	}

	float detectorEnvelope() const noexcept { return detectorEnvelope_; }
	float gainReductionDb() const noexcept { return gainReductionDb_; }
	float thresholdDb() const noexcept { return thresholdDb_; }

	static float thresholdDbForControl(float control) noexcept {
		control = std::isfinite(control) ? clamp(control, 0.f, 1.f) : kDefaultThresholdControl;
		return kMinThresholdDbfs + (kMaxThresholdDbfs - kMinThresholdDbfs) * control;
	}

	static float gainReductionDbForLevel(float levelDbfs, float thresholdDb) noexcept {
		if (!std::isfinite(levelDbfs))
			return 0.f;
		thresholdDb = std::isfinite(thresholdDb)
			? clamp(thresholdDb, kMinThresholdDbfs, kMaxThresholdDbfs) : kDefaultThresholdDbfs;
		const float overThresholdDb = levelDbfs - thresholdDb;
		const float halfKnee = 0.5f * kKneeWidthDb;
		if (overThresholdDb <= -halfKnee)
			return 0.f;
		const float slope = 1.f / kRatio - 1.f;
		if (overThresholdDb >= halfKnee)
			return slope * overThresholdDb;
		const float kneePosition = overThresholdDb + halfKnee;
		return slope * kneePosition * kneePosition / (2.f * kKneeWidthDb);
	}

private:
	float sampleRate_ = 48000.f;
	float detectorEnvelope_ = 0.f;
	float thresholdDb_ = kDefaultThresholdDbfs;
	float targetThresholdDb_ = kDefaultThresholdDbfs;
	float gainReductionDb_ = 0.f;
	float attackCoeff_ = 0.f;
	float releaseCoeff_ = 0.f;
	float thresholdSmoothingCoeff_ = 0.f;
	unsigned controlPeriod_ = 48;
	unsigned controlCounter_ = 0;

	static float clamp(float value, float low, float high) noexcept {
		return std::max(low, std::min(value, high));
	}
};

} // namespace bruer
