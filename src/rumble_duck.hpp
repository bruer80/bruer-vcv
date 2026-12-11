#pragma once

#include <algorithm>
#include <cmath>

namespace bruer {

// Kick-only envelope detector and shared wet gain. No storage is allocated in
// process(); all coefficient updates are bounded to the control-rate tick.
class StereoDuck {
public:
	static constexpr float kMinBeatRatio = 0.30f;
	static constexpr float kMaxBeatRatio = 1.80f;
	static constexpr float kDefaultBeatRatio = 1.00f;
	static constexpr float kDefaultControl = 0.6719500f; // log(1.00 / 0.30) / log(1.80 / 0.30)
	static constexpr float kProvisionalBeatSeconds = 0.5f;
	static constexpr float kAttack95Seconds = 0.002f;

	StereoDuck() noexcept { configureSampleRate(48000.f); }

	void configureSampleRate(float sampleRate) noexcept {
		if (!std::isfinite(sampleRate) || sampleRate < 1.f)
			sampleRate = 48000.f;
		sampleRate_ = sampleRate;
		controlPeriod_ = std::max(1u, static_cast<unsigned>(std::round(sampleRate_ / 1000.f)));
		attackCoeff_ = 1.f - std::exp(-std::log(1000.f) / (kAttack95Seconds * sampleRate_));
		detectorAttackCoeff_ = 1.f - std::exp(-1.f / (0.002f * sampleRate_));
		detectorReleaseCoeff_ = 1.f - std::exp(-1.f / (0.035f * sampleRate_));
		onsetAttackCoeff_ = 1.f - std::exp(-1.f / (0.00015f * sampleRate_));
		onsetReleaseCoeff_ = 1.f - std::exp(-1.f / (0.020f * sampleRate_));
		controlSmoothingCoeff_ = 1.f - std::exp(-1.f / (0.010f * sampleRate_));
		noiseFloorCoeff_ = 1.f - std::exp(-1.f / (0.5f * sampleRate_));
		retriggerSamples_ = static_cast<unsigned>(std::round(0.100f * sampleRate_));
		updateReleaseTarget(kDefaultControl, kProvisionalBeatSeconds);
		reset();
	}

	void reset() noexcept {
		updateReleaseTarget(kDefaultControl, kProvisionalBeatSeconds);
		gain_ = 1.f;
		detectorEnvelope_ = 0.f;
		onsetEnvelope_ = 0.f;
		noiseFloor_ = 0.f;
		smoothedControl_ = kDefaultControl;
		releaseCoeff_ = targetReleaseCoeff_;
		attackRemaining_ = 0;
		retriggerRemaining_ = 0;
		controlCounter_ = 0;
		armed_ = true;
	}

	// Returns the exact coefficient to apply to both wet channels. The original
	// mono kick sample is the sole detector input; clock and wet audio are absent.
	float process(float kickInput, float normalizedRecoveryControl, float beatPeriodSeconds) noexcept {
		if (!std::isfinite(kickInput))
			kickInput = 0.f;
		if (!std::isfinite(normalizedRecoveryControl))
			normalizedRecoveryControl = kDefaultControl;
		normalizedRecoveryControl = clamp(normalizedRecoveryControl, 0.f, 1.f);
		if (!std::isfinite(beatPeriodSeconds))
			beatPeriodSeconds = kProvisionalBeatSeconds;
		beatPeriodSeconds = clamp(beatPeriodSeconds, 60.f / 240.f, 60.f / 40.f);

		smoothedControl_ += (normalizedRecoveryControl - smoothedControl_) * controlSmoothingCoeff_;
		if (++controlCounter_ >= controlPeriod_) {
			controlCounter_ = 0;
			updateReleaseTarget(smoothedControl_, beatPeriodSeconds);
		}
		releaseCoeff_ += (targetReleaseCoeff_ - releaseCoeff_) * controlSmoothingCoeff_;

		const float magnitude = std::fabs(kickInput);
		const float detectorCoeff = magnitude > detectorEnvelope_ ? detectorAttackCoeff_ : detectorReleaseCoeff_;
		detectorEnvelope_ += (magnitude - detectorEnvelope_) * detectorCoeff;
		const float onsetCoeff = magnitude > onsetEnvelope_ ? onsetAttackCoeff_ : onsetReleaseCoeff_;
		onsetEnvelope_ += (magnitude - onsetEnvelope_) * onsetCoeff;
		const float noiseThreshold = noiseFloor_ * kNoiseThresholdRatio;
		const float threshold = noiseThreshold > kAbsoluteThreshold ? noiseThreshold : kAbsoluteThreshold;
		const float hysteresisTarget = threshold * kHysteresisRatio;
		const float hysteresis = hysteresisTarget > kAbsoluteHysteresis ? hysteresisTarget : kAbsoluteHysteresis;
		if (magnitude < threshold)
			noiseFloor_ += (magnitude - noiseFloor_) * noiseFloorCoeff_;
		if (retriggerRemaining_ > 0)
			--retriggerRemaining_;
		const float onsetDifference = onsetEnvelope_ - detectorEnvelope_;
		const bool envelopeTrigger = armed_ && detectorEnvelope_ >= threshold;
		const bool risingOnset = onsetEnvelope_ >= threshold
			&& onsetEnvelope_ > detectorEnvelope_ * kOnsetRatio
			&& onsetDifference >= std::max(kAbsoluteThreshold, threshold * kOnsetDifferenceRatio);
		if (attackRemaining_ == 0 && retriggerRemaining_ == 0 && (envelopeTrigger || risingOnset)) {
			armed_ = false;
			attackRemaining_ = attackDurationSamples_;
			retriggerRemaining_ = retriggerSamples_;
		}
		if (!armed_ && attackRemaining_ == 0 && detectorEnvelope_ <= hysteresis)
			armed_ = true;

		if (attackRemaining_ > 0) {
			gain_ += (0.f - gain_) * attackCoeff_;
			--attackRemaining_;
		} else {
			gain_ += (1.f - gain_) * releaseCoeff_;
		}
		return clamp(gain_, 0.f, 1.f);
	}

	float gain() const noexcept { return gain_; }
	float smoothedRecoverySeconds() const noexcept { return recoverySeconds_; }

	static float duckGainToEnvelopeVolts(float gDuck) noexcept {
		if (!std::isfinite(gDuck))
			gDuck = 1.f;
		return clamp(gDuck, 0.f, 1.f) * 10.f;
	}

	static float beatRatioForControl(float control) noexcept {
		control = std::isfinite(control) ? clamp(control, 0.f, 1.f) : kDefaultControl;
		return kMinBeatRatio * std::pow(kMaxBeatRatio / kMinBeatRatio, control);
	}

	static float controlForBeatRatio(float ratio) noexcept {
		ratio = std::isfinite(ratio) ? clamp(ratio, kMinBeatRatio, kMaxBeatRatio) : kDefaultBeatRatio;
		return std::log(ratio / kMinBeatRatio) / std::log(kMaxBeatRatio / kMinBeatRatio);
	}

	static float recoverySecondsForControl(float control, float beatPeriodSeconds) noexcept {
		if (!std::isfinite(beatPeriodSeconds))
			beatPeriodSeconds = kProvisionalBeatSeconds;
		beatPeriodSeconds = clamp(beatPeriodSeconds, 60.f / 240.f, 60.f / 40.f);
		return beatPeriodSeconds * beatRatioForControl(control);
	}

private:
	static constexpr float kAbsoluteThreshold = 0.006f;
	static constexpr float kAbsoluteHysteresis = 0.0024f;
	static constexpr float kNoiseThresholdRatio = 3.f;
	static constexpr float kHysteresisRatio = 0.4f;
	static constexpr float kOnsetRatio = 1.10f;
	static constexpr float kOnsetDifferenceRatio = 0.75f;
	static constexpr float kT95Divisor = 2.995732274f; // ln(20)
	float sampleRate_ = 48000.f;
	float gain_ = 1.f;
	float detectorEnvelope_ = 0.f;
	float onsetEnvelope_ = 0.f;
	float noiseFloor_ = 0.f;
	float smoothedControl_ = kDefaultControl;
	float recoverySeconds_ = 0.250f;
	float attackCoeff_ = 0.f;
	float detectorAttackCoeff_ = 0.f;
	float detectorReleaseCoeff_ = 0.f;
	float onsetAttackCoeff_ = 0.f;
	float onsetReleaseCoeff_ = 0.f;
	float controlSmoothingCoeff_ = 0.f;
	float noiseFloorCoeff_ = 0.f;
	float targetReleaseCoeff_ = 0.f;
	float releaseCoeff_ = 0.f;
	unsigned controlPeriod_ = 48;
	unsigned controlCounter_ = 0;
	unsigned retriggerSamples_ = 1200;
	unsigned retriggerRemaining_ = 0;
	unsigned attackDurationSamples_ = 0;
	unsigned attackRemaining_ = 0;
	bool armed_ = true;

	void updateReleaseTarget(float control, float beatPeriodSeconds) noexcept {
		const float seconds = recoverySecondsForControl(control, beatPeriodSeconds);
		recoverySeconds_ = seconds;
		targetReleaseCoeff_ = 1.f - std::exp(-1.f / (seconds / kT95Divisor * sampleRate_));
		attackDurationSamples_ = std::max(1u, static_cast<unsigned>(std::round(kAttack95Seconds * sampleRate_)));
	}

	static float clamp(float value, float low, float high) noexcept {
		return std::max(low, std::min(value, high));
	}
};

} // namespace bruer
