#include "rumble_duck.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace {

void check(bool condition, const char* message) {
	if (!condition) {
		std::fprintf(stderr, "FAIL: %s\n", message);
		std::exit(1);
	}
}

unsigned samplesFor(float sampleRate, float seconds) {
	return static_cast<unsigned>(std::lround(sampleRate * seconds));
}

float measureT95(float sampleRate, float bpm, float control) {
	const float beatPeriod = 60.f / bpm;
	bruer::StereoDuck duck;
	duck.configureSampleRate(sampleRate);
	duck.reset();
	for (unsigned i = 0; i < samplesFor(sampleRate, 0.12f); ++i)
		duck.process(0.f, control, beatPeriod);

	const unsigned limit = samplesFor(sampleRate,
		bruer::StereoDuck::kAttack95Seconds
		+ bruer::StereoDuck::recoverySecondsForControl(control, beatPeriod) + 0.02f);
	for (unsigned i = 0; i < limit; ++i) {
		const float gain = duck.process(i == 0 ? 1.f : 0.f, control, beatPeriod);
		if (i > samplesFor(sampleRate, 0.003f) && gain >= 0.95f)
			return static_cast<float>(i) / sampleRate;
	}
	return -1.f;
}

void testMappingAndDisplayInverse() {
	using bruer::StereoDuck;
	check(std::fabs(StereoDuck::kMinBeatRatio - 0.30f) < 1e-7f, "minimum ratio is 30% of a beat");
	check(std::fabs(StereoDuck::kMaxBeatRatio - 1.80f) < 1e-7f, "maximum ratio is 180% of a beat");
	check(std::fabs(StereoDuck::kDefaultBeatRatio - 1.f) < 1e-7f, "default ratio is 100% of a beat");
	check(std::fabs(StereoDuck::beatRatioForControl(0.f) - 0.30f) < 1e-6f, "control minimum maps to 30%");
	check(std::fabs(StereoDuck::beatRatioForControl(1.f) - 1.80f) < 1e-6f, "control maximum maps to 180%");
	check(std::fabs(StereoDuck::beatRatioForControl(-1.f) - 0.30f) < 1e-6f, "control clamps below zero");
	check(std::fabs(StereoDuck::beatRatioForControl(2.f) - 1.80f) < 1e-6f, "control clamps above one");
	check(std::fabs(StereoDuck::beatRatioForControl(StereoDuck::kDefaultControl) - 1.f) < 1e-6f,
		"default control maps to exactly one beat");
	check(std::fabs(StereoDuck::kDefaultControl - 0.6719500f) < 1e-7f,
		"default control is logarithmic inverse for one beat");

	for (float ratio : {0.30f, 0.45f, 1.f, 1.35f, 1.80f}) {
		const float control = StereoDuck::controlForBeatRatio(ratio);
		check(std::fabs(StereoDuck::beatRatioForControl(control) - ratio) < 2e-6f,
			"numeric display conversion round-trips through logarithmic control mapping");
		check(std::fabs(100.f * StereoDuck::beatRatioForControl(control) - 100.f * ratio) < 2e-4f,
			"numeric display reports 30–180 percent of beat");
	}
	check(std::fabs(StereoDuck::controlForBeatRatio(0.f)) < 1e-7f, "numeric entry clamps to 30% minimum");
	check(std::fabs(StereoDuck::controlForBeatRatio(2.f) - 1.f) < 1e-7f,
		"numeric entry clamps to 180% maximum");
	check(std::fabs(StereoDuck::controlForBeatRatio(NAN) - StereoDuck::kDefaultControl) < 1e-6f,
		"non-finite numeric entry falls back to default");
	std::puts("PASS logarithmic mapping, default, numeric display and inverse");
}

void testKnobRecoveryTime() {
	using bruer::StereoDuck;
	const float bpms[] = {40.f, 60.f, 90.f, 120.f, 180.f, 240.f};
	const float controls[] = {0.f, StereoDuck::kDefaultControl, 1.f};
	for (float bpm : bpms) {
		const float beatPeriod = 60.f / bpm;
		for (float control : controls) {
			const float ratio = StereoDuck::beatRatioForControl(control);
			const float expected = beatPeriod * ratio;
			const float measured = StereoDuck::recoverySecondsForControl(control, beatPeriod);
			check(std::fabs(measured - expected) < 2e-6f, "T95 scales with quarter period and selected ratio");
		}
	}
	std::puts("PASS DUCK knob T95 formula at six BPM values");
}

void testDuckEnvelopeOutputAndAudioIndependence() {
	using bruer::StereoDuck;
	check(StereoDuck::duckGainToEnvelopeVolts(1.f) == 10.f,
		"full wet gain maps to 10 V");
	check(StereoDuck::duckGainToEnvelopeVolts(0.5f) == 5.f,
		"50 percent wet gain maps to 5 V");
	check(StereoDuck::duckGainToEnvelopeVolts(0.f) == 0.f,
		"zero wet gain maps to 0 V");
	check(StereoDuck::duckGainToEnvelopeVolts(2.f) == 10.f
		&& StereoDuck::duckGainToEnvelopeVolts(-1.f) == 0.f,
		"duck output conversion clamps to 0–10 V");

	constexpr float sampleRate = 48000.f;
	const float bpms[] = {40.f, 60.f, 90.f, 120.f, 180.f, 240.f};
	const float controls[] = {0.f, StereoDuck::kDefaultControl, 1.f};
	for (float bpm : bpms) {
		const float beatPeriod = 60.f / bpm;
		for (float control : controls) {
			StereoDuck duck, audioReference;
			duck.configureSampleRate(sampleRate);
			audioReference.configureSampleRate(sampleRate);
			duck.reset();
			audioReference.reset();
			for (unsigned n = 0; n < samplesFor(sampleRate, 0.12f); ++n) {
				duck.process(0.f, control, beatPeriod);
				audioReference.process(0.f, control, beatPeriod);
			}
			float previousRecoveryOut = -1.f;
			float minAttackOut = 10.f;
			float t95Out = 0.f;
			const unsigned t95Sample = samplesFor(sampleRate,
				StereoDuck::kAttack95Seconds + StereoDuck::recoverySecondsForControl(control, beatPeriod));
			const unsigned total = t95Sample + samplesFor(sampleRate, 0.04f);
			for (unsigned n = 0; n <= total; ++n) {
				const float kick = n == 0 ? 1.f : 0.f;
				const float gDuck = duck.process(kick, control, beatPeriod);
				const float referenceGain = audioReference.process(kick, control, beatPeriod);
				const float duckEnvOut = StereoDuck::duckGainToEnvelopeVolts(gDuck);
				check(std::fabs(gDuck - referenceGain) < 1e-7f,
					"observing DUCK ENV OUT does not change the ducking state");
				check(std::fabs(duckEnvOut - gDuck * 10.f) < 1e-6f
					&& duckEnvOut >= 0.f && duckEnvOut <= 10.f,
					"DUCK ENV OUT follows exactly the applied gDuck within 0–10 V");
				const float wetInput = 0.37f;
			check(wetInput * gDuck == wetInput * referenceGain,
					"CV output calculation leaves wet audio gain unchanged");
				if (n < samplesFor(sampleRate, StereoDuck::kAttack95Seconds))
					minAttackOut = std::min(minAttackOut, duckEnvOut);
				if (n == t95Sample)
					t95Out = duckEnvOut;
				if (n > samplesFor(sampleRate, StereoDuck::kAttack95Seconds)) {
					if (previousRecoveryOut >= 0.f)
						check(duckEnvOut + 2e-5f >= previousRecoveryOut,
							"DUCK ENV OUT rises continuously while gDuck recovers");
					previousRecoveryOut = duckEnvOut;
				}
			}
			check(minAttackOut < 0.1f, "kick attack drives DUCK ENV OUT near 0 V");
			check(std::fabs(t95Out - 9.5f) < 0.2f,
				"DUCK ENV OUT follows the gain at the selected T95");
		}
	}
	std::puts("PASS DUCK ENV OUT attack/recovery at six BPM x three DUCK settings; audio path unchanged");
}

void testMeasuredT95() {
	const float sampleRates[] = {44100.f, 48000.f, 96000.f};
	const float bpms[] = {40.f, 60.f, 90.f, 120.f, 180.f, 240.f};
	const float controls[] = {0.f, bruer::StereoDuck::kDefaultControl, 1.f};
	for (float sampleRate : sampleRates) {
		for (float bpm : bpms) {
			const float beatPeriod = 60.f / bpm;
			for (float control : controls) {
				const float expected = bruer::StereoDuck::kAttack95Seconds
					+ bruer::StereoDuck::recoverySecondsForControl(control, beatPeriod);
				const float measured = measureT95(sampleRate, bpm, control);
				if (!(measured > 0.f && std::fabs(measured - expected) < 0.0031f))
					std::fprintf(stderr, "T95 mismatch sr=%.0f BPM=%.0f u=%.6f expected=%.6f measured=%.6f\n",
						sampleRate, bpm, control, expected, measured);
				check(measured > 0.f && std::fabs(measured - expected) < 0.0031f,
					"measured recovery reaches 95% at attack plus selected T95");
			}
		}
	}
	std::puts("PASS measured T95: 6 BPM x 3 sample rates x min/default/max control");
}

void testTapAttenuationAt120Bpm() {
	const float sampleRate = 48000.f;
	const float beatPeriod = 0.5f;
	const float tapTimes[] = {0.125f, 0.250f, 0.375f};
	const float controls[] = {0.f, bruer::StereoDuck::kDefaultControl, 1.f};
	for (float control : controls) {
		bruer::StereoDuck duck;
		duck.configureSampleRate(sampleRate);
		duck.reset();
		for (unsigned i = 0; i < samplesFor(sampleRate, 0.12f); ++i)
			duck.process(0.f, control, beatPeriod);
		float tapGains[3] = {};
		for (unsigned i = 0; i <= samplesFor(sampleRate, tapTimes[2]); ++i) {
			const float gain = duck.process(i == 0 ? 1.f : 0.f, control, beatPeriod);
			for (unsigned tap = 0; tap < 3; ++tap) {
				if (i == samplesFor(sampleRate, tapTimes[tap]))
					tapGains[tap] = gain;
			}
		}
		for (unsigned tap = 0; tap < 3; ++tap) {
			const float t = tapTimes[tap] - bruer::StereoDuck::kAttack95Seconds;
			const float t95 = bruer::StereoDuck::recoverySecondsForControl(control, beatPeriod);
			const float expected = 1.f - 0.999f * std::exp(-2.995732274f * t / t95);
			check(std::fabs(tapGains[tap] - expected) < 0.003f,
				"tap-time attenuation follows the measured DUCK recovery curve");
		}
	}
	std::puts("PASS expected gDuck attenuation at STEP 2/3/4 times at 120 BPM");
}

void testDetectorRetriggerAndFalseTriggers() {
	const float sampleRates[] = {44100.f, 48000.f, 96000.f};
	const float amplitudes[] = {0.1f, 0.2f, 1.f};
	const float beatPeriod = 0.5f;
	const float control = bruer::StereoDuck::kDefaultControl;
	for (float sampleRate : sampleRates) {
		for (float amplitude : amplitudes) {
			bruer::StereoDuck duck;
			duck.configureSampleRate(sampleRate);
			duck.reset();
			for (unsigned i = 0; i < samplesFor(sampleRate, 120.f); ++i)
				duck.process(0.f, control, beatPeriod);
			duck.process(amplitude, control, beatPeriod);
			for (unsigned i = 1; i < samplesFor(sampleRate, 0.12f); ++i)
				duck.process(0.f, control, beatPeriod);
			float minGain = 1.f;
			for (unsigned i = 0; i < samplesFor(sampleRate, 0.0025f); ++i)
				minGain = std::min(minGain, duck.process(i == 0 ? amplitude : 0.f, control, beatPeriod));
			if (!(minGain < 0.01f))
				std::fprintf(stderr, "retrigger miss sr=%.0f amplitude=%.3f minimum gain=%.6f\n", sampleRate, amplitude, minGain);
			check(minGain < 0.01f, "new audio kick retriggers duck during existing recovery");
		}

		bruer::StereoDuck duck;
		duck.configureSampleRate(sampleRate);
		duck.reset();
		float minNoiseGain = 1.f;
		for (unsigned i = 0; i < samplesFor(sampleRate, 0.2f); ++i) {
			const float noise = 0.004f * std::sin(2.f * 3.14159265f * 50.f * i / sampleRate);
			minNoiseGain = std::min(minNoiseGain, duck.process(noise, control, beatPeriod));
		}
		check(minNoiseGain > 0.999f, "subthreshold noise does not create a false kick trigger");
	}
	std::puts("PASS detector retrigger at 3 kick amplitudes and false-trigger rejection at 3 sample rates");
}

} // namespace

int main() {
	testMappingAndDisplayInverse();
	testKnobRecoveryTime();
	testDuckEnvelopeOutputAndAudioIndependence();
	testMeasuredT95();
	testTapAttenuationAt120Bpm();
	testDetectorRetriggerAndFalseTriggers();
}
