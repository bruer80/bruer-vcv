#include "rumble_low_mono.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <new>

namespace {

unsigned allocationCount = 0;

void check(bool condition, const char* message) {
	if (!condition) {
		std::fprintf(stderr, "FAIL: %s\n", message);
		std::exit(1);
	}
}

void testAtSampleRate(float sampleRate) {
	bruer::StereoLowMono filter;
	filter.configureSampleRate(sampleRate);
	for (float value : {-10.f, -3.2f, 0.f, 1.25f, 10.f}) {
		const auto output = filter.process(value, value);
		check(output.left == value && output.right == value,
			"mono input is unchanged because Side is zero");
	}

	const int frequencies[] = {50, 100, 200, 400, 1000, 5000};
	for (int frequency : frequencies) {
		filter.reset();
		double inputEnergy = 0.0;
		double outputEnergy = 0.0;
		const unsigned sampleCount = static_cast<unsigned>(sampleRate * 2.f);
		for (unsigned n = 0; n < sampleCount; ++n) {
			const float input = std::sin(2.f * 3.14159265358979323846f
				* frequency * n / sampleRate);
			const auto output = filter.process(input, -input);
			if (n > static_cast<unsigned>(sampleRate * 0.5f)) {
				inputEnergy += static_cast<double>(input) * input;
				outputEnergy += static_cast<double>(output.left) * output.left;
				check(std::fabs(output.left + output.right) < 1e-5f,
					"pure Side stays equal and opposite after processing");
			}
		}
		const float gain = static_cast<float>(std::sqrt(outputEnergy / inputEnergy));
		if (frequency == 100)
			check(gain < 0.07f, "Side is strongly reduced below cutoff");
		if (frequency == 200)
			check(std::fabs(gain - 0.7071068f) < 0.015f,
				"four-pole Butterworth is -3 dB at 200 Hz");
		if (frequency >= 1000)
			check(std::fabs(gain - 1.f) < 0.01f,
				"Side above cutoff is preserved");
	}

	filter.reset();
	for (unsigned n = 0; n < static_cast<unsigned>(sampleRate * 2.f); ++n) {
		const float mid = 0.7f * std::sin(2.f * 3.14159265358979323846f * 80.f * n / sampleRate);
		const float side = 0.6f * std::sin(2.f * 3.14159265358979323846f * 1500.f * n / sampleRate);
		const auto output = filter.process(mid + side, mid - side);
		const float outputMid = 0.5f * (output.left + output.right);
		check(std::fabs(outputMid - mid) < 2e-6f,
			"Mid remains unchanged while Side is filtered");
		check(std::isfinite(output.left) && std::isfinite(output.right),
			"filter remains stable and finite");
	}
	std::printf("PASS LOW MONO response/stability at %.0f Hz\n", sampleRate);
}

} // namespace

void* operator new(std::size_t size) {
	++allocationCount;
	if (void* memory = std::malloc(size))
		return memory;
	throw std::bad_alloc();
}

void* operator new[](std::size_t size) {
	++allocationCount;
	if (void* memory = std::malloc(size))
		return memory;
	throw std::bad_alloc();
}

void operator delete(void* memory) noexcept { std::free(memory); }
void operator delete[](void* memory) noexcept { std::free(memory); }

int main() {
	const float sampleRates[] = {44100.f, 48000.f, 96000.f};
	for (float sampleRate : sampleRates)
		testAtSampleRate(sampleRate);
	bruer::StereoLowMono filter;
	filter.configureSampleRate(48000.f);
	const unsigned before = allocationCount;
	float state = 0.f;
	for (unsigned n = 0; n < 200000; ++n) {
		const auto output = filter.process(state, -state);
		state = 0.99f * output.left + 0.01f * std::sin(n * 0.03f);
	}
	check(allocationCount == before, "LOW MONO process allocates no memory");
	std::puts("PASS LOW MONO mono compatibility, Mid invariance, stereo bandwidth and no allocations");
}
