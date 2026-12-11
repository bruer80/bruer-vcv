#include "rumble_clipper.hpp"
#include "rumble_compressor.hpp"
#include "rumble_space_wet.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <new>

namespace {

bool trackAllocations = false;
unsigned allocationCount = 0;

void check(bool condition, const char* message) {
	if (!condition) {
		std::fprintf(stderr, "FAIL: %s\n", message);
		std::exit(1);
	}
}

float db(float amplitude) {
	return 20.f * std::log10(std::max(amplitude, 1e-12f));
}

float amplitudeAtFrequency(const float* samples, unsigned count, float frequency, float sampleRate) {
	double real = 0.0;
	double imag = 0.0;
	for (unsigned n = 0; n < count; ++n) {
		const double phase = 6.283185307179586 * frequency * n / sampleRate;
		real += samples[n] * std::cos(phase);
		imag -= samples[n] * std::sin(phase);
	}
	return static_cast<float>(2.0 * std::sqrt(real * real + imag * imag) / count);
}

void testSpaceCvMappingAndSmoothing() {
	using bruer::StereoSpaceWetLevel;
	constexpr float knobSpace = 0.2f;
	check(StereoSpaceWetLevel::spaceFromCv(knobSpace, 0.f) == knobSpace,
		"0 V leaves SPACE knob exactly unchanged");
	check(StereoSpaceWetLevel::spaceFromCv(knobSpace, 5.f) == StereoSpaceWetLevel::kMaxSpace,
		"+5 V sweeps SPACE to its maximum");
	check(StereoSpaceWetLevel::spaceFromCv(knobSpace, -5.f) == 0.f,
		"-5 V sweeps SPACE to zero");
	check(StereoSpaceWetLevel::spaceFromCv(knobSpace, 10.f) == StereoSpaceWetLevel::kMaxSpace,
		"SPACE CV clamps above +5 V");
	check(StereoSpaceWetLevel::spaceFromCv(knobSpace, -10.f) == 0.f,
		"SPACE CV clamps below -5 V");
	check(StereoSpaceWetLevel::spaceFromCv(knobSpace, NAN) == knobSpace,
		"non-finite SPACE CV is neutral");
	check(StereoSpaceWetLevel::spaceFromCv(0.f, 5.f) == StereoSpaceWetLevel::kMaxSpace
		&& StereoSpaceWetLevel::spaceFromCv(StereoSpaceWetLevel::kMaxSpace, -5.f) == 0.f,
		"SPACE CV scales toward the corresponding parameter endpoint");

	StereoSpaceWetLevel wet;
	wet.configureSampleRate(48000.f);
	wet.reset(knobSpace);
	const float targetSpace = StereoSpaceWetLevel::spaceFromCv(knobSpace, 5.f);
	const float firstGain = wet.process(targetSpace);
	check(firstGain > StereoSpaceWetLevel::targetForSpace(knobSpace) && firstGain < 1.f,
		"existing SPACE wet smoothing makes CV transitions gradual");
	for (unsigned i = 0; i < 48000; ++i)
		wet.process(targetSpace);
	check(wet.gain() > 0.9999f, "smoothed SPACE CV reaches full-wet endpoint");
	std::puts("PASS SPACE CV neutral/endpoints/clamp and existing wet smoothing");
}

void testClipperBypassAndLatency() {
	bruer::StereoLinkedClipper4x clipper;
	clipper.configureSampleRate(48000.f);
	std::array<float, 128> input{};
	for (unsigned i = 0; i < input.size(); ++i)
		input[i] = 3.f * std::sin(0.31f * i) + (i == 40 ? 1.f : 0.f);
	for (unsigned i = 0; i < input.size(); ++i) {
		const auto out = clipper.process(input[i], -0.25f * input[i], 0.f);
		const float expectedL = i >= bruer::StereoLinkedClipper4x::kLatencySamples
			? input[i - bruer::StereoLinkedClipper4x::kLatencySamples] : 0.f;
		const float expectedR = -0.25f * expectedL;
		check(out.left == expectedL && out.right == expectedR,
			"zero CLIP is bit-exact delayed bypass with fixed FIR latency");
	}
	clipper.reset();
	double real = 0.0;
	double imag = 0.0;
	constexpr float sr = 48000.f;
	constexpr float frequency = 997.f;
	for (unsigned i = 0; i < 24000; ++i) {
		const float x = 0.1f * std::sin(6.28318530718f * frequency * i / sr);
		const auto out = clipper.process(x, x, 0.001f);
		if (i > 6000) {
			const double phase = 6.28318530718 * frequency * i / sr;
			real += out.left * std::cos(phase);
			imag += out.left * std::sin(phase);
		}
	}
	const float measuredDelay = static_cast<float>(-std::atan2(real, imag)
		/ (6.28318530718 * frequency / sr));
	check(std::fabs(measuredDelay - bruer::StereoLinkedClipper4x::kLatencySamples) < 0.08f,
		"4x FIR path aligns to the fixed bypass latency");
	std::puts("PASS CLIP zero is bit-exact with fixed 8-sample latency");
}

void testClipperBypassCrossfades() {
	constexpr float sampleRate = 48000.f;
	constexpr unsigned rampSamples = static_cast<unsigned>(sampleRate
		* bruer::StereoLinkedClipper4x::kBypassCrossfadeSeconds);
	bruer::StereoLinkedClipper4x clipper;
	clipper.configureSampleRate(sampleRate);
	float previous = 0.f;
	float maxActivationStep = 0.f;
	float maxReleaseStep = 0.f;
	float maxProcessedStep = 0.f;
	float maxBypassStep = 0.f;
	unsigned maxActivationIndex = 0;
	unsigned maxReleaseIndex = 0;
	float activationStartMix = 0.f;
	float activationEndMix = 0.f;
	float releaseStartMix = 0.f;
	float releaseEndMix = 0.f;
	for (unsigned n = 0; n < 1800; ++n) {
		const float x = 12.f * std::sin(6.28318530718f * 997.f * n / sampleRate);
		const float amount = n < 200 ? 0.f : (n < 800 ? 1.f : 0.f);
		const float y = clipper.process(x, x, amount).left;
		if (n == 199)
			check(y == 12.f * std::sin(6.28318530718f * 997.f * (n - 8) / sampleRate),
				"bypass is exact immediately before CLIP activation");
		if (n == 200)
			activationStartMix = clipper.processedMix();
		if (n == 200 + rampSamples - 1)
			activationEndMix = clipper.processedMix();
		if (n >= 200 && n < 200 + rampSamples && std::fabs(y - previous) > maxActivationStep) {
			maxActivationStep = std::fabs(y - previous);
			maxActivationIndex = n;
		}
		if (n == 800)
			releaseStartMix = clipper.processedMix();
		if (n == 800 + rampSamples - 1)
			releaseEndMix = clipper.processedMix();
		if (n >= 800 && n < 800 + rampSamples && std::fabs(y - previous) > maxReleaseStep) {
			maxReleaseStep = std::fabs(y - previous);
			maxReleaseIndex = n;
		}
		if (n >= 720 && n < 799)
			maxProcessedStep = std::max(maxProcessedStep, std::fabs(y - previous));
		if (n >= 1300 && n < 1700)
			maxBypassStep = std::max(maxBypassStep, std::fabs(y - previous));
		previous = y;
	}
	check(activationStartMix > 0.f && activationEndMix == 1.f,
		"0-to-100 CLIP crossfade reaches processed path over the finite ramp");
	check(releaseStartMix < 1.f && releaseEndMix == 0.f,
		"100-to-0 CLIP crossfade returns to exact bypass over the finite ramp");
	std::printf("CLIP transition/stable max adjacent steps: %.4f at %u / %.4f at %u vs %.4f/%.4f V\n",
		maxActivationStep, maxActivationIndex, maxReleaseStep, maxReleaseIndex, maxProcessedStep, maxBypassStep);
	const float maxStableStep = std::max(maxProcessedStep, maxBypassStep);
	check(maxActivationStep <= maxStableStep + 1.f && maxReleaseStep <= maxStableStep + 1.f,
		"both CLIP transitions have no anomalous output jumps");
	std::printf("PASS CLIP bypass crossfades: %.1f ms ramps, maximum adjacent steps %.4f/%.4f V\n",
		1000.f * rampSamples / sampleRate, maxActivationStep, maxReleaseStep);
}

void testClipperCeilingLinkingAndStability() {
	const float rates[] = {44100.f, 48000.f, 96000.f};
	for (float sampleRate : rates) {
		bruer::StereoLinkedClipper4x clipper;
		clipper.configureSampleRate(sampleRate);
		float peak = 0.f;
		float maxRatioError = 0.f;
		float previousLeft = 0.f;
		float maxStep = 0.f;
		for (unsigned n = 0; n < static_cast<unsigned>(sampleRate * 0.5f); ++n) {
			const float left = 18.f * std::sin(6.28318530718f * 997.f * n / sampleRate);
			const float right = 0.4f * left;
			const auto out = clipper.process(left, right, 1.f);
			check(std::isfinite(out.left) && std::isfinite(out.right), "clipper output remains finite");
			peak = std::max(peak, std::max(std::fabs(out.left), std::fabs(out.right)));
			if (n > sampleRate * 0.1f) {
				maxRatioError = std::max(maxRatioError, std::fabs(out.right - 0.4f * out.left));
				maxStep = std::max(maxStep, std::fabs(out.left - previousLeft));
			}
			previousLeft = out.left;
		}
		check(maxStep < 30.f, "clipper output transition stays bounded by its fixed ceiling");
		check(peak <= bruer::StereoLinkedClipper4x::kCeilingVolts + 1e-4f,
			"ceiling is respected after FIR decimation");
		check(maxRatioError < 2e-3f, "common instantaneous gain preserves L/R ratio");
		check(clipper.decimatorL1Norm() >= 1.f, "FIR L1 norm is available for internal ceiling margin");
		check(clipper.internalCeilingVolts() < clipper.targetCeilingVolts(),
			"internal clipping ceiling includes decimation FIR margin");
		check(clipper.guardActivations() == 0,
			"conservative FIR margin keeps the final output guard inactive during steady clipping");
		std::printf("PASS clipper %.0f Hz: peak %.5f V / ceiling %.5f V, max step %.4f V, internal ceiling %.4f V, guard hits %u\n",
			sampleRate, peak, clipper.targetCeilingVolts(), maxStep, clipper.internalCeilingVolts(), clipper.guardActivations());
	}
}

void testClipperSymmetryAndDrive() {
	bruer::StereoLinkedClipper4x clipper;
	clipper.configureSampleRate(48000.f);
	float peakPositive = 0.f;
	float peakNegative = 0.f;
	float maxDrive = 1.f;
	for (unsigned n = 0; n < 48000; ++n) {
		const float x = 9.f * std::sin(6.28318530718f * 600.f * n / 48000.f);
		const auto y = clipper.process(x, -x, 1.f);
		if (n > 2000) {
			peakPositive = std::max(peakPositive, y.left);
			peakNegative = std::max(peakNegative, -y.left);
		}
		maxDrive = std::max(maxDrive, clipper.currentDrive());
	}
	check(std::fabs(peakPositive - peakNegative) < 2e-3f, "clipper curve is polarity symmetric");
	check(std::fabs(maxDrive - std::pow(10.f, 18.f / 20.f)) < 0.03f, "+18 dB drive reaches its specified linear gain");
	std::puts("PASS CLIP symmetric transfer and 0–18 dB drive mapping");
}

void testOversamplingAliasReduction() {
	constexpr float sampleRate = 48000.f;
	constexpr unsigned count = 24000;
	constexpr float frequency = 17000.f;
	constexpr float inputAmplitude = 5.f;
	constexpr float drive = 7.943282f;
	constexpr float ceiling = bruer::StereoLinkedClipper4x::kCeilingVolts;
	std::array<float, count> oversampledOutput{};
	std::array<float, count> baseRateOutput{};
	bruer::StereoLinkedClipper4x clipper;
	clipper.configureSampleRate(sampleRate);
	for (unsigned n = 0; n < count + 2000; ++n) {
		const float x = inputAmplitude * std::sin(6.28318530718f * frequency * n / sampleRate);
		const auto y = clipper.process(x, x, 1.f);
		if (n >= 2000) {
			const unsigned index = n - 2000;
			oversampledOutput[index] = y.left;
			const float driven = drive * x;
			baseRateOutput[index] = std::max(-ceiling, std::min(ceiling, driven));
		}
	}
	const float aliasOversampled = std::hypot(
		amplitudeAtFrequency(oversampledOutput.data(), count, 3000.f, sampleRate),
		amplitudeAtFrequency(oversampledOutput.data(), count, 11000.f, sampleRate));
	const float aliasBaseRate = std::hypot(
		amplitudeAtFrequency(baseRateOutput.data(), count, 3000.f, sampleRate),
		amplitudeAtFrequency(baseRateOutput.data(), count, 11000.f, sampleRate));
	std::printf("alias components 3/11 kHz: 4x %.5f V, base-rate %.5f V\n", aliasOversampled, aliasBaseRate);
	check(aliasOversampled < aliasBaseRate * 0.75f,
		"4x FIR oversampling reduces folded third/fifth harmonic aliases");
	std::puts("PASS 4x oversampling reduces alias components versus base-rate clipping");
}

void testCompressorCurveAndThreshold() {
	using bruer::StereoLinkedCompressor;
	check(std::fabs(StereoLinkedCompressor::thresholdDbForControl(0.f) + 24.f) < 1e-6f,
		"threshold control minimum is -24 dBFS");
	check(std::fabs(StereoLinkedCompressor::thresholdDbForControl(0.75f) + 6.f) < 1e-6f,
		"threshold default is -6 dBFS");
	check(std::fabs(StereoLinkedCompressor::thresholdDbForControl(1.f)) < 1e-6f,
		"threshold control maximum is 0 dBFS");
	check(StereoLinkedCompressor::gainReductionDbForLevel(-12.f, -6.f) == 0.f,
		"compressor remains neutral below knee");
	check(std::fabs(StereoLinkedCompressor::gainReductionDbForLevel(0.f, -6.f) + 4.5f) < 1e-5f,
		"4:1 ratio produces -4.5 dB gain reduction at 6 dB over threshold");
	const float atLowKnee = StereoLinkedCompressor::gainReductionDbForLevel(-9.f, -6.f);
	const float atThreshold = StereoLinkedCompressor::gainReductionDbForLevel(-6.f, -6.f);
	const float atHighKnee = StereoLinkedCompressor::gainReductionDbForLevel(-3.f, -6.f);
	check(atLowKnee == 0.f && atThreshold < 0.f && atHighKnee < atThreshold,
		"6 dB soft knee is continuous and monotonic");
	check(std::fabs(atHighKnee + 2.25f) < 1e-5f, "soft knee meets the 4:1 curve at its upper boundary");
	std::puts("PASS COMP threshold, 4:1 compression curve, 6 dB knee and 0 dB makeup");
}

void testCompressorLinkingDynamicsAndStability() {
	const float rates[] = {44100.f, 48000.f, 96000.f};
	for (float sampleRate : rates) {
		bruer::StereoLinkedCompressor timing;
		timing.configureSampleRate(sampleRate);
		for (unsigned n = 0; n < static_cast<unsigned>(sampleRate * bruer::StereoLinkedCompressor::kAttackSeconds); ++n)
			timing.process(10.f, 10.f, 0.75f);
		const float expectedAttack = 10.f * (1.f - std::exp(-1.f));
		check(std::fabs(timing.detectorEnvelope() - expectedAttack) < 0.01f,
			"30 ms compressor attack has the specified one-pole time constant");
		for (unsigned n = 0; n < static_cast<unsigned>(sampleRate * bruer::StereoLinkedCompressor::kReleaseSeconds); ++n)
			timing.process(0.f, 0.f, 0.75f);
		const float expectedRelease = expectedAttack * std::exp(-1.f);
		check(std::fabs(timing.detectorEnvelope() - expectedRelease) < 0.02f,
			"100 ms compressor release has the specified one-pole time constant");

		bruer::StereoLinkedCompressor comp;
		comp.configureSampleRate(sampleRate);
		float maxRatioError = 0.f;
		float maxOutput = 0.f;
		float previousGainReduction = 0.f;
		for (unsigned n = 0; n < static_cast<unsigned>(sampleRate * 0.35f); ++n) {
			const float left = n < sampleRate * 0.2f ? 10.f : 0.f;
			const float right = n < sampleRate * 0.2f ? 5.f : 0.f;
			const auto out = comp.process(left, right, 0.75f);
			check(std::isfinite(out.left) && std::isfinite(out.right), "compressor remains finite through attack/release");
			if (n > sampleRate * 0.15f && n < sampleRate * 0.2f)
				maxRatioError = std::max(maxRatioError, std::fabs(out.right - 0.5f * out.left));
			maxOutput = std::max(maxOutput, std::max(std::fabs(out.left), std::fabs(out.right)));
			previousGainReduction = comp.gainReductionDb();
		}
		check(maxRatioError < 1e-4f, "one shared gain reduction preserves stereo ratio");
		check(maxOutput <= 10.f && maxOutput > 0.f, "compressor with 0 dB makeup does not create gain above peak input");
		check(comp.gainReductionDb() == 0.f, "release returns to unity after signal ends");
		(void)previousGainReduction;
		std::printf("PASS compressor %.0f Hz: linked ratio, finite envelope, peak %.4f V, release to 0 dB GR\n",
			sampleRate, maxOutput);
	}
}

void testNoAllocationsAndCpu() {
	allocationCount = 0;
	trackAllocations = true;
	float x = 0.f;
	bruer::StereoLinkedClipper4x allocClipper;
	bruer::StereoLinkedCompressor allocCompressor;
	allocClipper.configureSampleRate(48000.f);
	allocCompressor.configureSampleRate(48000.f);
	for (unsigned n = 0; n < 20000; ++n) {
		x = 0.995f * x + 0.08f * std::sin(0.031f * n);
		const auto clipped = allocClipper.process(x * 20.f, x * 12.f, 0.7f);
		const auto compressed = allocCompressor.process(clipped.left, clipped.right, 0.75f);
		x += 0.001f * (compressed.left - compressed.right);
	}
	trackAllocations = false;
	check(allocationCount == 0, "clipper/compressor process path makes no dynamic allocations");
	std::printf("PASS no allocations in 20k clipper/compressor process calls\n");
	const float rates[] = {44100.f, 48000.f, 96000.f};
	for (float sampleRate : rates) {
		bruer::StereoLinkedClipper4x clipper;
		bruer::StereoLinkedCompressor comp;
		clipper.configureSampleRate(sampleRate);
		comp.configureSampleRate(sampleRate);
		const unsigned count = static_cast<unsigned>(sampleRate);
		x = 0.f;
		const auto start = std::chrono::steady_clock::now();
		for (unsigned n = 0; n < count; ++n) {
			x = 0.995f * x + 0.08f * std::sin(0.031f * n);
			const auto clipped = clipper.process(x * 20.f, x * 12.f, 0.7f);
			const auto compressed = comp.process(clipped.left, clipped.right, 0.75f);
			x += 0.001f * (compressed.left - compressed.right);
		}
		const auto end = std::chrono::steady_clock::now();
		const double milliseconds = std::chrono::duration<double, std::milli>(end - start).count();
		std::printf("CPU %.0f Hz: %.2f ms per 1 s audio (%.2f%% of one core)\n",
			sampleRate, milliseconds, 100.0 * milliseconds / 1000.0);
	}
}

} // namespace

void* operator new(std::size_t size) {
	if (trackAllocations)
		++allocationCount;
	if (void* memory = std::malloc(size))
		return memory;
	throw std::bad_alloc();
}

void* operator new[](std::size_t size) {
	if (trackAllocations)
		++allocationCount;
	if (void* memory = std::malloc(size))
		return memory;
	throw std::bad_alloc();
}

void operator delete(void* memory) noexcept { std::free(memory); }
void operator delete[](void* memory) noexcept { std::free(memory); }

int main() {
	testSpaceCvMappingAndSmoothing();
	testClipperBypassAndLatency();
	testClipperBypassCrossfades();
	testClipperCeilingLinkingAndStability();
	testClipperSymmetryAndDrive();
	testOversamplingAliasReduction();
	testCompressorCurveAndThreshold();
	testCompressorLinkingDynamicsAndStability();
	testNoAllocationsAndCpu();
}
