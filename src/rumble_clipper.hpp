#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace bruer {

class StereoLinkedClipper4x {
public:
	struct Output {
		float left = 0.f;
		float right = 0.f;
	};

	static constexpr unsigned kOversampling = 4;
	static constexpr unsigned kFirTaps = 33;
	static constexpr unsigned kLatencySamples = 8;
	static constexpr float kMaxDriveDb = 18.f;
	static constexpr float kCeilingDbfs = 6.f;
	static constexpr float kCeilingVolts = 19.952623f;
	static constexpr float kDriveSmoothingSeconds = 0.010f;
	static constexpr float kBypassCrossfadeSeconds = 0.010f;
	static constexpr float kControlRateHz = 1000.f;

	StereoLinkedClipper4x() noexcept {
		buildFir();
		configureSampleRate(48000.f);
	}

	void configureSampleRate(float sampleRate) noexcept {
		if (!std::isfinite(sampleRate) || sampleRate < 1.f)
			sampleRate = 48000.f;
		sampleRate_ = sampleRate;
		driveSmoothingCoeff_ = 1.f - std::exp(-1.f / (sampleRate_ * kDriveSmoothingSeconds));
		bypassCrossfadeStep_ = 1.f / (sampleRate_ * kBypassCrossfadeSeconds);
		controlPeriod_ = std::max(1u, static_cast<unsigned>(std::round(sampleRate_ / kControlRateHz)));
		reset();
	}

	void reset() noexcept {
		for (auto& channel : upHistory_)
			channel.fill(0.f);
		for (auto& channel : downHistory_)
			channel.fill(0.f);
		for (auto& channel : bypassDelay_)
			channel.fill(0.f);
		upPosition_ = 0;
		downPosition_ = 0;
		bypassPosition_ = 0;
		controlCounter_ = 0;
		drive_ = 1.f;
		targetDrive_ = 1.f;
		processedMix_ = 0.f;
		lastGuardGain_ = 1.f;
		guardActivations_ = 0;
	}

	Output process(float left, float right, float normalizedAmount) noexcept {
		left = std::isfinite(left) ? left : 0.f;
		right = std::isfinite(right) ? right : 0.f;
		normalizedAmount = std::isfinite(normalizedAmount)
			? clamp(normalizedAmount, 0.f, 1.f) : 0.f;
		const float targetProcessedMix = normalizedAmount > 0.f ? 1.f : 0.f;
		if (processedMix_ < targetProcessedMix)
			processedMix_ = std::min(targetProcessedMix, processedMix_ + bypassCrossfadeStep_);
		else if (processedMix_ > targetProcessedMix)
			processedMix_ = std::max(targetProcessedMix, processedMix_ - bypassCrossfadeStep_);

		if (++controlCounter_ >= controlPeriod_) {
			controlCounter_ = 0;
			targetDrive_ = std::pow(10.f, kMaxDriveDb * normalizedAmount / 20.f);
		}
		drive_ += (targetDrive_ - drive_) * driveSmoothingCoeff_;

		const float delayedLeft = bypassDelay_[0][bypassPosition_];
		const float delayedRight = bypassDelay_[1][bypassPosition_];
		bypassDelay_[0][bypassPosition_] = left;
		bypassDelay_[1][bypassPosition_] = right;
		if (++bypassPosition_ == kLatencySamples)
			bypassPosition_ = 0;

		float decimatedLeft = 0.f;
		float decimatedRight = 0.f;
		for (unsigned phase = 0; phase < kOversampling; ++phase) {
			const float upLeft = upsample(0, phase == 0 ? left : 0.f);
			const float upRight = upsample(1, phase == 0 ? right : 0.f);
			const float drivenLeft = upLeft * drive_;
			const float drivenRight = upRight * drive_;
			const float drivenPeak = std::max(std::fabs(drivenLeft), std::fabs(drivenRight));
			const float linkedGain = drivenPeak > internalCeilingVolts_
				? internalCeilingVolts_ / drivenPeak : 1.f;
			const float clippedLeft = drivenLeft * linkedGain;
			const float clippedRight = drivenRight * linkedGain;
			const float phaseLeft = downsample(0, clippedLeft);
			const float phaseRight = downsample(1, clippedRight);
			if (phase == 0) {
				decimatedLeft = phaseLeft;
				decimatedRight = phaseRight;
			}
		}

		// The internal L1 margin bounds FIR reconstruction; this shared guard
		// catches any residual floating-point overshoot at the output samples.
		const float outputPeak = std::max(std::fabs(decimatedLeft), std::fabs(decimatedRight));
		lastGuardGain_ = outputPeak > kCeilingVolts ? kCeilingVolts / outputPeak : 1.f;
		if (lastGuardGain_ < 1.f)
			++guardActivations_;
		decimatedLeft *= lastGuardGain_;
		decimatedRight *= lastGuardGain_;

		Output output;
		output.left = delayedLeft + (decimatedLeft - delayedLeft) * processedMix_;
		output.right = delayedRight + (decimatedRight - delayedRight) * processedMix_;
		return output;
	}

	float targetCeilingVolts() const noexcept { return kCeilingVolts; }
	float internalCeilingVolts() const noexcept { return internalCeilingVolts_; }
	float decimatorL1Norm() const noexcept { return decimatorL1Norm_; }
	float lastGuardGain() const noexcept { return lastGuardGain_; }
	unsigned guardActivations() const noexcept { return guardActivations_; }
	float currentDrive() const noexcept { return drive_; }
	float processedMix() const noexcept { return processedMix_; }

private:
	static constexpr float kPi = 3.14159265358979323846f;
	static constexpr float kCutoffCyclesPerHighRateSample = 0.1125f;
	std::array<float, kFirTaps> prototype_{};
	std::array<float, kFirTaps> interpolationFir_{};
	std::array<std::array<float, kFirTaps>, 2> upHistory_{};
	std::array<std::array<float, kFirTaps>, 2> downHistory_{};
	std::array<std::array<float, kLatencySamples>, 2> bypassDelay_{};
	std::size_t upPosition_ = 0;
	std::size_t downPosition_ = 0;
	unsigned bypassPosition_ = 0;
	unsigned controlCounter_ = 0;
	unsigned controlPeriod_ = 48;
	float sampleRate_ = 48000.f;
	float driveSmoothingCoeff_ = 0.f;
	float bypassCrossfadeStep_ = 0.f;
	float drive_ = 1.f;
	float targetDrive_ = 1.f;
	float processedMix_ = 0.f;
	float decimatorL1Norm_ = 1.f;
	float internalCeilingVolts_ = 0.f;
	float lastGuardGain_ = 1.f;
	unsigned guardActivations_ = 0;

	void buildFir() noexcept {
		const float center = 0.5f * static_cast<float>(kFirTaps - 1);
		float sum = 0.f;
		for (unsigned i = 0; i < kFirTaps; ++i) {
			const float x = static_cast<float>(i) - center;
			const float arg = 2.f * kCutoffCyclesPerHighRateSample * x;
			const float sinc = std::fabs(arg) < 1e-7f
				? 1.f : std::sin(kPi * arg) / (kPi * arg);
			const float window = 0.42f
				- 0.5f * std::cos(2.f * kPi * i / (kFirTaps - 1))
				+ 0.08f * std::cos(4.f * kPi * i / (kFirTaps - 1));
			prototype_[i] = 2.f * kCutoffCyclesPerHighRateSample * sinc * window;
			sum += prototype_[i];
		}
		for (float& coefficient : prototype_)
			coefficient /= sum;
		for (unsigned i = 0; i < kFirTaps; ++i)
			interpolationFir_[i] = 4.f * prototype_[i];
		decimatorL1Norm_ = 0.f;
		for (float coefficient : prototype_)
			decimatorL1Norm_ += std::fabs(coefficient);
		internalCeilingVolts_ = kCeilingVolts / decimatorL1Norm_;
	}

	float upsample(unsigned channel, float input) noexcept {
		upHistory_[channel][upPosition_] = input;
		float output = 0.f;
		std::size_t index = upPosition_;
		for (unsigned tap = 0; tap < kFirTaps; ++tap) {
			output += interpolationFir_[tap] * upHistory_[channel][index];
			index = index == 0 ? kFirTaps - 1 : index - 1;
		}
		if (channel == 1 && upPosition_ + 1 == kFirTaps)
			upPosition_ = 0;
		else if (channel == 1)
			++upPosition_;
		return output;
	}

	float downsample(unsigned channel, float input) noexcept {
		downHistory_[channel][downPosition_] = input;
		float output = 0.f;
		std::size_t index = downPosition_;
		for (unsigned tap = 0; tap < kFirTaps; ++tap) {
			output += prototype_[tap] * downHistory_[channel][index];
			index = index == 0 ? kFirTaps - 1 : index - 1;
		}
		if (channel == 1 && downPosition_ + 1 == kFirTaps)
			downPosition_ = 0;
		else if (channel == 1)
			++downPosition_;
		return output;
	}

	static float clamp(float value, float low, float high) noexcept {
		return std::max(low, std::min(value, high));
	}
};

} // namespace bruer
