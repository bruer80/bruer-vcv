#pragma once

#include <algorithm>
#include <cmath>

namespace bruer {

// Converts the complete stereo mix to Mid/Side, then applies a 4-pole
// Butterworth high-pass to Side only. The TPT SVF sections have no added delay.
class StereoLowMono {
public:
	struct Output {
		float left = 0.f;
		float right = 0.f;
	};

	static constexpr float kCutoffHz = 200.f;
	static constexpr unsigned kSectionCount = 2;
	static constexpr float kFeedback[kSectionCount] = {1.8477591f, 0.7653669f};

	StereoLowMono() noexcept { configureSampleRate(48000.f); }

	void configureSampleRate(float sampleRate) noexcept {
		if (!std::isfinite(sampleRate) || sampleRate < 1.f)
			sampleRate = 48000.f;
		sampleRate_ = sampleRate;
		const float g = std::tan(kPi * kCutoffHz / sampleRate_);
		for (unsigned section = 0; section < kSectionCount; ++section) {
			a1_[section] = 1.f / (1.f + g * (g + kFeedback[section]));
			a2_[section] = g * a1_[section];
			a3_[section] = g * a2_[section];
		}
		reset();
	}

	void reset() noexcept {
		for (unsigned section = 0; section < kSectionCount; ++section) {
			integrator1_[section] = 0.f;
			integrator2_[section] = 0.f;
		}
	}

	Output process(float left, float right) noexcept {
		if (!std::isfinite(left))
			left = 0.f;
		if (!std::isfinite(right))
			right = 0.f;
		const float mid = 0.5f * (left + right);
		const float side = 0.5f * (left - right);
		float filteredSide = side;
		for (unsigned section = 0; section < kSectionCount; ++section)
			filteredSide = processHighPassSection(section, filteredSide);
		Output output;
		output.left = mid + filteredSide;
		output.right = mid - filteredSide;
		return output;
	}

private:
	static constexpr float kPi = 3.14159265358979323846f;
	float sampleRate_ = 48000.f;
	float a1_[kSectionCount] = {};
	float a2_[kSectionCount] = {};
	float a3_[kSectionCount] = {};
	float integrator1_[kSectionCount] = {};
	float integrator2_[kSectionCount] = {};

	float processHighPassSection(unsigned section, float input) noexcept {
		float& integrator1 = integrator1_[section];
		float& integrator2 = integrator2_[section];
		const float v3 = input - integrator2;
		const float band = a1_[section] * integrator1 + a2_[section] * v3;
		const float low = integrator2 + a2_[section] * integrator1 + a3_[section] * v3;
		integrator1 = 2.f * band - integrator1;
		integrator2 = 2.f * low - integrator2;
		return input - kFeedback[section] * band - low;
	}
};

} // namespace bruer
