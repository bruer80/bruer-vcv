#pragma once

#include <algorithm>
#include <cmath>

namespace bruer {

class StereoSoftSaturator {
public:
	struct Output {
		float left = 0.f;
		float right = 0.f;
	};

	// The fixed SPACE feed-forward factor accommodates the measured rise in wet
	// level as decay increases, keeping the color subtle over the full SPACE range.
	static constexpr float kBaseDrivePerVolt = 0.2376f;
	static constexpr float kSpaceDriveCompensation = 2.f;
	static constexpr float kMakeupGain = 1.03f;

	Output process(float left, float right, float space = 0.4f) const noexcept {
		if (!std::isfinite(left))
			left = 0.f;
		if (!std::isfinite(right))
			right = 0.f;
		space = std::isfinite(space) ? clamp(space, 0.f, 1.f) : 0.4f;
		const float drive = kBaseDrivePerVolt / (1.f + kSpaceDriveCompensation * space * space);
		Output output;
		output.left = shape(left, drive);
		output.right = shape(right, drive);
		return output;
	}

private:
	static float shape(float input, float drive) noexcept {
		return kMakeupGain * std::tanh(drive * input) / drive;
	}

	static float clamp(float value, float low, float high) noexcept {
		return std::max(low, std::min(value, high));
	}
};

} // namespace bruer
