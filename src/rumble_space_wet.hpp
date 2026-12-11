#pragma once

#include <algorithm>
#include <cmath>

namespace bruer {

class StereoSpaceWetLevel {
public:
	static constexpr float kFullWetSpace = 0.4f;
	static constexpr float kMaxSpace = 0.5f;
	static constexpr float kSmoothingSeconds = 0.025f;
	static constexpr float kCvRangeVolts = 5.f;

	StereoSpaceWetLevel() noexcept { configureSampleRate(48000.f); }

	void configureSampleRate(float sampleRate) noexcept {
		if (!std::isfinite(sampleRate) || sampleRate < 1.f)
			sampleRate = 48000.f;
		smoothingCoeff_ = 1.f - std::exp(-1.f / (kSmoothingSeconds * sampleRate));
	}

	void reset(float space) noexcept {
		gain_ = targetForSpace(space);
	}

	float process(float space) noexcept {
		const float target = targetForSpace(space);
		gain_ += (target - gain_) * smoothingCoeff_;
		if (target == 0.f && gain_ < kZeroSnapThreshold)
			gain_ = 0.f;
		else if (target == 1.f && gain_ > 1.f - kFullWetSnapThreshold)
			gain_ = 1.f;
		return gain_;
	}

	float gain() const noexcept { return gain_; }

	static float spaceFromCv(float knobSpace, float cvVoltage) noexcept {
		knobSpace = std::isfinite(knobSpace) ? clamp(knobSpace, 0.f, kMaxSpace) : kFullWetSpace;
		cvVoltage = std::isfinite(cvVoltage) ? clamp(cvVoltage, -kCvRangeVolts, kCvRangeVolts) : 0.f;
		const float manual = knobSpace / kMaxSpace;
		const float normalizedCv = cvVoltage / kCvRangeVolts;
		const float modulated = normalizedCv >= 0.f
			? manual + normalizedCv * (1.f - manual)
			: manual + normalizedCv * manual;
		return kMaxSpace * clamp(modulated, 0.f, 1.f);
	}

	static float targetForSpace(float space) noexcept {
		if (!std::isfinite(space))
			space = kFullWetSpace;
		space = clamp(space, 0.f, kMaxSpace);
		const float x = clamp(space / kFullWetSpace, 0.f, 1.f);
		return x * x * (3.f - 2.f * x);
	}

private:
	static constexpr float kZeroSnapThreshold = 1e-6f;
	static constexpr float kFullWetSnapThreshold = 1e-7f;
	float smoothingCoeff_ = 0.f;
	float gain_ = 1.f;

	static float clamp(float value, float low, float high) noexcept {
		return std::max(low, std::min(value, high));
	}
};

} // namespace bruer
