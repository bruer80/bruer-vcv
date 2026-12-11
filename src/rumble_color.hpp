#pragma once

#include <algorithm>
#include <cmath>

namespace bruer {

class StereoLowPass4Pole {
public:
	struct Output {
		float left = 0.f;
		float right = 0.f;
	};

	static constexpr float kMinCutoffHz = 100.f;
	static constexpr float kMaxCutoffHz = 12000.f;
	static constexpr float kControlRateHz = 1000.f;
	static constexpr float kControlSmoothingSeconds = 0.02f;
	static constexpr float kCoefficientSmoothingSeconds = 0.01f;
	static constexpr unsigned kSectionCount = 2;
	static constexpr unsigned kChannelCount = 2;

	StereoLowPass4Pole() {
		configureSampleRate(48000.f);
	}

	void configureSampleRate(float sampleRate) noexcept {
		if (!std::isfinite(sampleRate) || sampleRate < 1.f)
			sampleRate = 48000.f;
		sampleRate_ = sampleRate;
		controlSmoothingCoeff_ = 1.f - std::exp(-1.f / (sampleRate_ * kControlSmoothingSeconds));
		coefficientSmoothingCoeff_ = 1.f - std::exp(-1.f / (sampleRate_ * kCoefficientSmoothingSeconds));
		controlPhase_ = 0.0;
		color_ = 0.5f;
		updateTargetCoefficient(color_);
		g_ = targetG_;
		clearStates();
	}

	void reset() noexcept {
		clearStates();
		color_ = targetColor_;
		g_ = targetG_;
		controlPhase_ = 0.0;
	}

	Output process(float left, float right, float color) noexcept {
		if (!std::isfinite(left))
			left = 0.f;
		if (!std::isfinite(right))
			right = 0.f;
		color = std::isfinite(color) ? clamp(color, 0.f, 1.f) : 0.5f;
		color_ += (color - color_) * controlSmoothingCoeff_;

		controlPhase_ += kControlRateHz;
		if (controlPhase_ >= sampleRate_) {
			controlPhase_ -= sampleRate_;
			updateTargetCoefficient(color_);
		}
		g_ += (targetG_ - g_) * coefficientSmoothingCoeff_;
		float a1[kSectionCount];
		float a2[kSectionCount];
		float a3[kSectionCount];
		for (unsigned section = 0; section < kSectionCount; ++section) {
			a1[section] = 1.f / (1.f + g_ * (g_ + kFeedback[section]));
			a2[section] = g_ * a1[section];
			a3[section] = g_ * a2[section];
		}

		Output output;
		output.left = processChannel(0, left, a1, a2, a3);
		output.right = processChannel(1, right, a1, a2, a3);
		return output;
	}

	float targetCutoffHz() const noexcept {
		return targetCutoffHz_;
	}

private:
	static constexpr float kPi = 3.14159265358979323846f;
	static constexpr float kFeedback[kSectionCount] = {1.8477591f, 0.7653669f};
	float states_[kChannelCount][kSectionCount][2] = {};
	float sampleRate_ = 48000.f;
	float color_ = 0.5f;
	float targetColor_ = 0.5f;
	float targetCutoffHz_ = 1095.445f;
	float targetG_ = 0.f;
	float g_ = 0.f;
	float controlSmoothingCoeff_ = 0.f;
	float coefficientSmoothingCoeff_ = 0.f;
	double controlPhase_ = 0.0;

	static float clamp(float value, float low, float high) noexcept {
		return std::max(low, std::min(value, high));
	}

	void clearStates() noexcept {
		for (unsigned channel = 0; channel < kChannelCount; ++channel) {
			for (unsigned section = 0; section < kSectionCount; ++section) {
				states_[channel][section][0] = 0.f;
				states_[channel][section][1] = 0.f;
			}
		}
	}

	void updateTargetCoefficient(float color) noexcept {
		targetColor_ = clamp(color, 0.f, 1.f);
		targetCutoffHz_ = kMinCutoffHz * std::pow(kMaxCutoffHz / kMinCutoffHz, targetColor_);
		targetG_ = std::tan(kPi * targetCutoffHz_ / sampleRate_);
	}

	float processChannel(unsigned channel, float input, const float* a1, const float* a2, const float* a3) noexcept {
		float output = input;
		for (unsigned section = 0; section < kSectionCount; ++section) {
			float& integrator1 = states_[channel][section][0];
			float& integrator2 = states_[channel][section][1];
			const float v3 = output - integrator2;
			const float v1 = a1[section] * integrator1 + a2[section] * v3;
			const float v2 = integrator2 + a2[section] * integrator1 + a3[section] * v3;
			integrator1 = 2.f * v1 - integrator1;
			integrator2 = 2.f * v2 - integrator2;
			output = v2;
		}
		return output;
	}
};

} // namespace bruer
