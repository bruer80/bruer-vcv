#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <vector>

namespace bruer {

class StereoReverb {
public:
	struct Output {
		float left = 0.f;
		float right = 0.f;
	};

	static constexpr float kMinT60Seconds = 0.25f;
	static constexpr float kMaxT60Seconds = 8.f;
	static constexpr float kDampingAtMinSpaceHz = 4500.f;
	static constexpr float kDampingAtMaxSpaceHz = 1800.f;
	static constexpr float kMinDiffusion = 0.55f;
	static constexpr float kMaxDiffusion = 0.75f;
	static constexpr float kWetOutputGain = 3.f;
	static constexpr float kSpaceSmoothingSeconds = 0.02f;
	static constexpr float kControlRateHz = 1000.f;
	static constexpr float kT60SmoothingSeconds = 0.035f;
	static constexpr float kDampingSmoothingSeconds = 0.02f;
	static constexpr float kFeedbackSmoothingSeconds = 0.025f;
	static constexpr float kDiffusionSmoothingSeconds = 0.015f;
	static constexpr float kMinModulationDepthSeconds = 0.00015f;
	static constexpr float kMaxModulationDepthSeconds = 0.0007f;
	static constexpr float kModulationDepthSmoothingSeconds = 0.03f;
	static constexpr float kModulationSmoothingSeconds = 0.015f;
	static constexpr float kMaxSampleRate = 96000.f;
	static constexpr unsigned kLineCount = 8;

	StereoReverb() {
		for (unsigned i = 0; i < kLineCount; ++i) {
			const std::size_t capacity = static_cast<std::size_t>(std::ceil(kLineSeconds[i] * kMaxSampleRate))
				+ static_cast<std::size_t>(std::ceil(kMaxModulationDepthSeconds * kMaxSampleRate)) + 4;
			lines_[i].assign(capacity, 0.f);
		}
		for (unsigned i = 0; i < kDiffuserCount; ++i) {
			const std::size_t capacity = static_cast<std::size_t>(std::ceil(kDiffuserSeconds[i] * kMaxSampleRate)) + 4;
			diffusers_[i].assign(capacity, 0.f);
		}
		configureSampleRate(48000.f);
	}

	// Storage is allocated and zero-initialized in the constructor. This only
	// selects active delay lengths, so it is also safe for sample-rate events.
	void configureSampleRate(float sampleRate) noexcept {
		if (!std::isfinite(sampleRate) || sampleRate < 1.f)
			sampleRate = 48000.f;
		sampleRate_ = std::min(sampleRate, kMaxSampleRate);
		spaceSmoothingCoeff_ = 1.f - std::exp(-1.f / (sampleRate_ * kSpaceSmoothingSeconds));
		t60SmoothingCoeff_ = 1.f - std::exp(-1.f / (sampleRate_ * kT60SmoothingSeconds));
		dampingSmoothingCoeff_ = 1.f - std::exp(-1.f / (sampleRate_ * kDampingSmoothingSeconds));
		feedbackSmoothingCoeff_ = 1.f - std::exp(-1.f / (sampleRate_ * kFeedbackSmoothingSeconds));
		diffusionSmoothingCoeff_ = 1.f - std::exp(-1.f / (sampleRate_ * kDiffusionSmoothingSeconds));
		modulationDepthSmoothingCoeff_ = 1.f - std::exp(-1.f / (sampleRate_ * kModulationDepthSmoothingSeconds));
		modulationSmoothingCoeff_ = 1.f - std::exp(-1.f / (sampleRate_ * kModulationSmoothingSeconds));
		for (unsigned i = 0; i < kLineCount; ++i) {
			lineBaseDelaySamples_[i] = std::max<std::size_t>(1, static_cast<std::size_t>(std::lround(kLineSeconds[i] * sampleRate_)));
			lineBaseDelayFloat_[i] = static_cast<float>(lineBaseDelaySamples_[i]);
			lineHistoryRequired_[i] = lineBaseDelaySamples_[i]
				+ static_cast<std::size_t>(std::ceil(kMaxModulationDepthSeconds * sampleRate_));
			lineBufferLengths_[i] = std::min(lines_[i].size(), lineBaseDelaySamples_[i]
				+ lineHistoryRequired_[i] - lineBaseDelaySamples_[i] + 2);
			lineBufferLengthFloat_[i] = static_cast<float>(lineBufferLengths_[i]);
			linePositions_[i] = 0;
			dampingState_[i] = 0.f;
			modulationPhases_[i] = kInitialModulationPhases[i];
			modulationOffsetsSamples_[i] = 0.f;
			targetModulationOffsetsSamples_[i] = 0.f;
		}
		for (unsigned i = 0; i < kDiffuserCount; ++i) {
			diffuserLengths_[i] = std::max<std::size_t>(1, static_cast<std::size_t>(std::lround(kDiffuserSeconds[i] * sampleRate_)));
			diffuserPositions_[i] = 0;
		}
		processedSamples_ = 0;
		space_ = 0.4f;
		controlPhase_ = 0.0;
		updateTargetCoefficients();
		modulationDepthSeconds_ = kMinModulationDepthSeconds
			+ (kMaxModulationDepthSeconds - kMinModulationDepthSeconds) * space_;
		targetModulationDepthSeconds_ = modulationDepthSeconds_;
		updateTargetModulation();
		t60Seconds_ = targetT60Seconds_;
		updateTargetFeedbackGains(t60Seconds_);
		dampingCoeff_ = targetDampingCoeff_;
		diffusion_ = targetDiffusion_;
		for (unsigned i = 0; i < kLineCount; ++i)
			feedbackGains_[i] = targetFeedbackGains_[i];
	}

	void reset() noexcept {
		for (unsigned i = 0; i < kLineCount; ++i) {
			linePositions_[i] = 0;
			dampingState_[i] = 0.f;
			modulationOffsetsSamples_[i] = 0.f;
		}
		for (unsigned i = 0; i < kDiffuserCount; ++i)
			diffuserPositions_[i] = 0;
		processedSamples_ = 0;
	}

	Output process(float input, float space) noexcept {
		if (!std::isfinite(input))
			input = 0.f;
		space = std::isfinite(space) ? clamp(space, 0.f, 1.f) : 0.4f;
		space_ += static_cast<float>((space - space_) * spaceSmoothingCoeff_);
		controlPhase_ += kControlRateHz;
		if (controlPhase_ >= sampleRate_) {
			controlPhase_ -= sampleRate_;
			updateTargetCoefficients();
			updateTargetFeedbackGains(t60Seconds_);
			targetModulationDepthSeconds_ = kMinModulationDepthSeconds
				+ (kMaxModulationDepthSeconds - kMinModulationDepthSeconds) * space_;
			updateTargetModulation();
		}

		// Smooth each DSP coefficient independently at audio rate between the
		// 1 kHz target updates to prevent control-rate steps in the audio path.
		t60Seconds_ += (targetT60Seconds_ - t60Seconds_) * t60SmoothingCoeff_;
		dampingCoeff_ += (targetDampingCoeff_ - dampingCoeff_) * dampingSmoothingCoeff_;
		diffusion_ += (targetDiffusion_ - diffusion_) * diffusionSmoothingCoeff_;
		modulationDepthSeconds_ += (targetModulationDepthSeconds_ - modulationDepthSeconds_) * modulationDepthSmoothingCoeff_;
		for (unsigned i = 0; i < kLineCount; ++i) {
			feedbackGains_[i] += (targetFeedbackGains_[i] - feedbackGains_[i]) * feedbackSmoothingCoeff_;
			modulationOffsetsSamples_[i] += (targetModulationOffsetsSamples_[i] - modulationOffsetsSamples_[i]) * modulationSmoothingCoeff_;
		}

		float diffused = input;
		for (unsigned i = 0; i < kDiffuserCount; ++i)
			diffused = processAllpass(i, diffused, diffusion_);

		float delayed[kLineCount];
		for (unsigned i = 0; i < kLineCount; ++i) {
			const float delaySamples = lineBaseDelayFloat_[i] + modulationOffsetsSamples_[i];
			const float delayedRaw = processedSamples_ >= lineHistoryRequired_[i]
				? readFractionalDelay(i, delaySamples) : 0.f;
			dampingState_[i] += dampingCoeff_ * (delayedRaw - dampingState_[i]);
			delayed[i] = dampingState_[i];
		}
		float feedback[kLineCount] = {delayed[0], delayed[1], delayed[2], delayed[3], delayed[4], delayed[5], delayed[6], delayed[7]};
		hadamard(feedback);

		float outputVector[kLineCount];
		for (unsigned i = 0; i < kLineCount; ++i) {
			const float inputSign = (i == 1 || i == 3 || i == 5 || i == 7) ? -1.f : 1.f;
			lines_[i][linePositions_[i]] = 0.125f * inputSign * diffused + feedbackGains_[i] * feedback[i] * kInvSqrt8;
			outputVector[i] = delayed[i];
			if (++linePositions_[i] == lineBufferLengths_[i])
				linePositions_[i] = 0;
		}

		hadamard(outputVector);
		const float left = outputVector[0] * kInvSqrt8 * kWetOutputGain;
		const float right = outputVector[1] * kInvSqrt8 * kWetOutputGain;
		for (unsigned i = 0; i < kDiffuserCount; ++i) {
			if (++diffuserPositions_[i] == diffuserLengths_[i])
				diffuserPositions_[i] = 0;
		}
		++processedSamples_;
		Output output;
		output.left = left;
		output.right = right;
		return output;
	}

	float smoothedSpace() const noexcept {
		return space_;
	}

	float targetT60Seconds() const noexcept {
		return targetT60Seconds_;
	}

	float targetDampingHz() const noexcept {
		return targetDampingHz_;
	}

	float modulationOffsetSeconds(unsigned line) const noexcept {
		return line < kLineCount ? modulationOffsetsSamples_[line] / sampleRate_ : 0.f;
	}

	float modulationFrequencyHz(unsigned line) const noexcept {
		return line < kLineCount ? kModulationFrequenciesHz[line] : 0.f;
	}

	float feedbackGain(unsigned line) const noexcept {
		return line < kLineCount ? feedbackGains_[line] : 0.f;
	}

	std::size_t allocatedSamples() const noexcept {
		std::size_t total = 0;
		for (unsigned i = 0; i < kLineCount; ++i)
			total += lines_[i].size();
		for (unsigned i = 0; i < kDiffuserCount; ++i)
			total += diffusers_[i].size();
		return total;
	}

private:
	static constexpr float kPi = 3.14159265358979323846f;
	static constexpr float kLn1000 = 6.907755278982137f;
	static constexpr float kInvSqrt8 = 0.353553390593274f;
	static constexpr unsigned kDiffuserCount = 4;
	static constexpr float kTwoPi = 6.28318530717958647692f;
	// The normalized SPACE control maps exponentially from 250 ms to 8 s T60.
	// Damping cutoff is geometric from 4.5 to 1.8 kHz as SPACE rises; diffusion
	// moves linearly from 0.55 to 0.75. No high-pass stage rolls off the bass.
	// FDN delay lengths are seconds and scale with the active sample rate.
	static constexpr float kLineSeconds[kLineCount] = {0.0297f, 0.0371f, 0.0411f, 0.0437f, 0.0479f, 0.0531f, 0.0591f, 0.0617f};
	static constexpr float kDiffuserSeconds[kDiffuserCount] = {0.0053f, 0.0071f, 0.0101f, 0.0137f};
	static constexpr float kModulationFrequenciesHz[kLineCount] = {0.083f, 0.101f, 0.127f, 0.149f, 0.173f, 0.191f, 0.113f, 0.197f};
	static constexpr float kInitialModulationPhases[kLineCount] = {0.2f, 1.31f, 2.67f, 4.12f, 5.44f, 0.83f, 3.38f, 5.91f};
	std::array<std::vector<float>, kLineCount> lines_;
	std::array<std::vector<float>, kDiffuserCount> diffusers_;
	std::size_t lineBaseDelaySamples_[kLineCount] = {};
	std::size_t lineHistoryRequired_[kLineCount] = {};
	std::size_t lineBufferLengths_[kLineCount] = {};
	float lineBaseDelayFloat_[kLineCount] = {};
	float lineBufferLengthFloat_[kLineCount] = {};
	std::size_t diffuserLengths_[kDiffuserCount] = {};
	std::size_t linePositions_[kLineCount] = {};
	std::size_t diffuserPositions_[kDiffuserCount] = {};
	float dampingState_[kLineCount] = {};
	float sampleRate_ = 48000.f;
	float space_ = 0.4f;
	float spaceSmoothingCoeff_ = 0.f;
	float targetT60Seconds_ = 1.f;
	float t60Seconds_ = 1.f;
	float targetDampingCoeff_ = 0.f;
	float dampingCoeff_ = 0.f;
	float targetDampingHz_ = kDampingAtMinSpaceHz;
	float targetFeedbackGains_[kLineCount] = {};
	float feedbackGains_[kLineCount] = {};
	float targetDiffusion_ = kMinDiffusion + (kMaxDiffusion - kMinDiffusion) * 0.4f;
	float diffusion_ = kMinDiffusion + (kMaxDiffusion - kMinDiffusion) * 0.4f;
	float t60SmoothingCoeff_ = 0.f;
	float dampingSmoothingCoeff_ = 0.f;
	float feedbackSmoothingCoeff_ = 0.f;
	float diffusionSmoothingCoeff_ = 0.f;
	float modulationDepthSeconds_ = kMinModulationDepthSeconds;
	float targetModulationDepthSeconds_ = kMinModulationDepthSeconds;
	float modulationDepthSmoothingCoeff_ = 0.f;
	float modulationSmoothingCoeff_ = 0.f;
	float modulationPhases_[kLineCount] = {};
	float modulationOffsetsSamples_[kLineCount] = {};
	float targetModulationOffsetsSamples_[kLineCount] = {};
	double controlPhase_ = 0.0;
	std::size_t processedSamples_ = 0;

	static float clamp(float value, float low, float high) noexcept {
		return std::max(low, std::min(value, high));
	}

	void updateTargetCoefficients() noexcept {
		targetT60Seconds_ = kMinT60Seconds * std::pow(kMaxT60Seconds / kMinT60Seconds, space_);
		targetDampingHz_ = kDampingAtMinSpaceHz * std::pow(kDampingAtMaxSpaceHz / kDampingAtMinSpaceHz, space_);
		targetDampingCoeff_ = 1.f - std::exp(-2.f * kPi * targetDampingHz_ / sampleRate_);
		targetDiffusion_ = kMinDiffusion + (kMaxDiffusion - kMinDiffusion) * space_;
	}

	void updateTargetModulation() noexcept {
		for (unsigned i = 0; i < kLineCount; ++i) {
			modulationPhases_[i] += kTwoPi * kModulationFrequenciesHz[i] / kControlRateHz;
			if (modulationPhases_[i] >= kTwoPi)
				modulationPhases_[i] -= kTwoPi;
			targetModulationOffsetsSamples_[i] = std::sin(modulationPhases_[i]) * modulationDepthSeconds_ * sampleRate_;
		}
	}

	float readFractionalDelay(unsigned line, float delaySamples) const noexcept {
		const std::size_t length = lineBufferLengths_[line];
		const float floatLength = lineBufferLengthFloat_[line];
		float position = static_cast<float>(linePositions_[line]) - delaySamples;
		if (position < 0.f)
			position += floatLength;
		if (position >= floatLength)
			position -= floatLength;
		const std::size_t index0 = static_cast<std::size_t>(position);
		const std::size_t index1 = index0 + 1 == length ? 0 : index0 + 1;
		const float fraction = position - static_cast<float>(index0);
		return lines_[line][index0] + (lines_[line][index1] - lines_[line][index0]) * fraction;
	}

	void updateTargetFeedbackGains(float t60) noexcept {
		for (unsigned i = 0; i < kLineCount; ++i) {
			const float gain = std::exp(-kLn1000 * kLineSeconds[i] / t60);
			// Convex smoothing between gains below 1 preserves strict contraction.
			targetFeedbackGains_[i] = std::min(gain, 0.999999f);
		}
	}

	float processAllpass(unsigned index, float input, float coefficient) noexcept {
		const std::size_t length = diffuserLengths_[index];
		const float delayed = processedSamples_ >= length ? diffusers_[index][diffuserPositions_[index]] : 0.f;
		const float output = delayed - coefficient * input;
		diffusers_[index][diffuserPositions_[index]] = input + coefficient * output;
		return output;
	}

	static void hadamard(float values[kLineCount]) noexcept {
		for (unsigned span = 1; span < kLineCount; span *= 2) {
			for (unsigned base = 0; base < kLineCount; base += 2 * span) {
				for (unsigned i = 0; i < span; ++i) {
					const float a = values[base + i];
					const float b = values[base + span + i];
					values[base + i] = a + b;
					values[base + span + i] = a - b;
				}
			}
		}
	}
};

} // namespace bruer
