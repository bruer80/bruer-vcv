#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace bruer {

class RumbleTapEngine {
public:
	struct Output {
		float kickDry = 0.f;
		float step2 = 0.f;
		float step3 = 0.f;
		float step4 = 0.f;

		float mono() const noexcept {
			return kickDry + step2 + step3 + step4;
		}

		float tapSum() const noexcept {
			return step2 + step3 + step4;
		}
	};

	static constexpr float kInitialBpm = 120.f;
	static constexpr float kMinBpm = 40.f;
	static constexpr float kMaxBpm = 240.f;
	static constexpr unsigned kDefaultClockMultiplier = 4;
	static constexpr float kTempoFilterSeconds = 0.25f;
	static constexpr float kDelayGlideSeconds = 0.1f;
	static constexpr float kLevelSmoothingSeconds = 0.005f;
	static constexpr unsigned kMaxTapPulses = 3;

	void configureSampleRate(float sampleRate) {
		if (!std::isfinite(sampleRate) || sampleRate < 1.f)
			sampleRate = 48000.f;

		sampleRate_ = sampleRate;
		const double maxPeriod = 60.0 / static_cast<double>(kMinBpm);
		const std::size_t required = static_cast<std::size_t>(std::ceil(
			static_cast<double>(sampleRate_) * maxPeriod * kMaxTapPulses / 3.0)) + 4;
		buffer_.assign(required, 0.f);
		writeIndex_ = 0;
		validSamples_ = 0;
		sampleCounter_ = 0;
		hasClockEdge_ = false;
		hasValidPeriod_ = false;
		acquireNextValidPeriod_ = true;
		snapDelaysThisSample_ = false;
		clockHigh_ = false;
		filteredPeriodSeconds_ = 60.f / kInitialBpm;
		clockMultiplier_ = kDefaultClockMultiplier;
		requestedClockMultiplier_ = kDefaultClockMultiplier;
		for (unsigned i = 0; i < 3; ++i)
			delaySamples_[i] = filteredPeriodSeconds_ * sampleRate_ * tapMultiplier(i) / clockMultiplier_;
		delayGlideCoeff_ = 1.0 - std::exp(-1.0 / (static_cast<double>(sampleRate_) * kDelayGlideSeconds));
		levelSmoothingCoeff_ = 1.0 - std::exp(-1.0 / (static_cast<double>(sampleRate_) * kLevelSmoothingSeconds));
		for (unsigned i = 0; i < 3; ++i)
			smoothedLevels_[i] = 0.f;
	}

	void reset() {
		writeIndex_ = 0;
		validSamples_ = 0;
		sampleCounter_ = 0;
		hasClockEdge_ = false;
		hasValidPeriod_ = false;
		acquireNextValidPeriod_ = true;
		snapDelaysThisSample_ = false;
		clockHigh_ = false;
		filteredPeriodSeconds_ = 60.f / kInitialBpm;
		clockMultiplier_ = kDefaultClockMultiplier;
		requestedClockMultiplier_ = kDefaultClockMultiplier;
		for (unsigned i = 0; i < 3; ++i)
			delaySamples_[i] = filteredPeriodSeconds_ * sampleRate_ * tapMultiplier(i) / clockMultiplier_;
		for (unsigned i = 0; i < 3; ++i)
			smoothedLevels_[i] = 0.f;
	}

	Output process(float input, float clockVoltage, const float* levels,
		unsigned requestedClockMultiplier = kDefaultClockMultiplier) noexcept {
		Output out;
		out.kickDry = std::isfinite(input) ? input : 0.f;
		requestedClockMultiplier_ = requestedClockMultiplier == 3 ? 3 : 4;
		if (!buffer_.empty()) {
			processClock(clockVoltage);
			buffer_[writeIndex_] = out.kickDry;
			if (validSamples_ < buffer_.size())
				++validSamples_;

			float* values[3] = {&out.step2, &out.step3, &out.step4};
			for (unsigned i = 0; i < 3; ++i) {
				const double target = static_cast<double>(filteredPeriodSeconds_) * sampleRate_ * tapMultiplier(i) / clockMultiplier_;
				if (snapDelaysThisSample_)
					delaySamples_[i] = target;
				else
					delaySamples_[i] += (target - delaySamples_[i]) * delayGlideCoeff_;
				const float levelTarget = clampFloat(levels[i], 0.f, 1.f);
				smoothedLevels_[i] += static_cast<float>((levelTarget - smoothedLevels_[i]) * levelSmoothingCoeff_);
				*values[i] = hasValidPeriod_ ? readDelayed(delaySamples_[i]) * smoothedLevels_[i] : 0.f;
			}
			snapDelaysThisSample_ = false;

			if (++writeIndex_ == buffer_.size())
				writeIndex_ = 0;
			++sampleCounter_;
			return out;
		}
		return out;
	}

	float estimatedStepSeconds() const noexcept {
		return filteredPeriodSeconds_ / static_cast<float>(clockMultiplier_);
	}

	float estimatedBeatSeconds() const noexcept {
		return filteredPeriodSeconds_;
	}

	float estimatedBpm() const noexcept {
		return 60.f / filteredPeriodSeconds_;
	}

	unsigned clockMultiplier() const noexcept {
		return clockMultiplier_;
	}

	std::size_t bufferSize() const noexcept {
		return buffer_.size();
	}

	std::size_t validSamples() const noexcept {
		return validSamples_;
	}

private:
	std::vector<float> buffer_;
	float sampleRate_ = 48000.f;
	float filteredPeriodSeconds_ = 60.f / kInitialBpm;
	double delaySamples_[3] = {};
	double delayGlideCoeff_ = 0.0;
	double levelSmoothingCoeff_ = 0.0;
	float smoothedLevels_[3] = {};
	std::size_t writeIndex_ = 0;
	std::size_t validSamples_ = 0;
	std::uint64_t sampleCounter_ = 0;
	std::uint64_t lastClockEdgeSample_ = 0;
	bool hasClockEdge_ = false;
	bool hasValidPeriod_ = false;
	bool acquireNextValidPeriod_ = true;
	bool snapDelaysThisSample_ = false;
	bool clockHigh_ = false;
	unsigned clockMultiplier_ = kDefaultClockMultiplier;
	unsigned requestedClockMultiplier_ = kDefaultClockMultiplier;

	static float clampFloat(float value, float low, float high) noexcept {
		return value < low ? low : (value > high ? high : value);
	}

	static unsigned tapMultiplier(unsigned index) noexcept {
		// STEP 2, STEP 3, and STEP 4 read 1, 2, and 3 clock periods respectively.
		return index + 1;
	}

	void processClock(float voltage) noexcept {
		if (!clockHigh_ && voltage >= 1.f) {
			clockHigh_ = true;
			clockEdge();
		}
		else if (clockHigh_ && voltage <= 0.1f) {
			clockHigh_ = false;
		}
	}

	void clockEdge() noexcept {
		if (!hasClockEdge_)
			clockMultiplier_ = requestedClockMultiplier_;
		if (hasClockEdge_) {
			const std::uint64_t elapsedSamples = sampleCounter_ - lastClockEdgeSample_;
			const float measured = static_cast<float>(elapsedSamples) / sampleRate_;
			const float minPeriod = 60.f / kMaxBpm;
			const float maxPeriod = 60.f / kMinBpm;
			const float sampleTolerance = 1.f / sampleRate_;
			if (measured < minPeriod - sampleTolerance)
				return;
			if (measured > maxPeriod + sampleTolerance) {
				clockMultiplier_ = requestedClockMultiplier_;
				lastClockEdgeSample_ = sampleCounter_;
				acquireNextValidPeriod_ = true;
				return;
			}
			const float boundedPeriod = clampFloat(measured, minPeriod, maxPeriod);
			clockMultiplier_ = requestedClockMultiplier_;
			if (acquireNextValidPeriod_) {
				filteredPeriodSeconds_ = boundedPeriod;
				acquireNextValidPeriod_ = false;
				const bool wasAcquired = hasValidPeriod_;
				hasValidPeriod_ = true;
				// Before the first acquisition taps are muted, so it is safe to
				// establish both BPM and subdivision immediately, even if the mode
				// changed between the two acquisition edges.
				snapDelaysThisSample_ = !wasAcquired;
			}
			else {
				const float alpha = 1.f - std::exp(-boundedPeriod / kTempoFilterSeconds);
				filteredPeriodSeconds_ += alpha * (boundedPeriod - filteredPeriodSeconds_);
			}
		}
		// Valid edges advance the interval reference. Too-short glitches are
		// ignored above without moving it; long gaps re-anchor without changing tempo.
		lastClockEdgeSample_ = sampleCounter_;
		hasClockEdge_ = true;
	}

	float readDelayed(double delaySamples) const noexcept {
		if (buffer_.empty() || validSamples_ == 0)
			return 0.f;
		delaySamples = std::max(1.0, std::min(delaySamples, static_cast<double>(buffer_.size() - 2)));
		if (static_cast<double>(validSamples_) < std::ceil(delaySamples) + 1.0)
			return 0.f;

		double position = static_cast<double>(writeIndex_) - delaySamples;
		if (position < 0.0)
			position += static_cast<double>(buffer_.size());
		const std::size_t index0 = static_cast<std::size_t>(position);
		const std::size_t index1 = index0 + 1 == buffer_.size() ? 0 : index0 + 1;
		const float fraction = static_cast<float>(position - static_cast<double>(index0));
		return buffer_[index0] + (buffer_[index1] - buffer_[index0]) * fraction;
	}
};

} // namespace bruer
