# If RACK_DIR is not defined when calling the Makefile, default to two directories above
RACK_DIR ?= ../..

# FLAGS will be passed to both the C and C++ compiler
FLAGS +=
CFLAGS +=
CXXFLAGS +=

# Careful about linking to shared libraries, since you can't assume much about the user's environment and library search path.
# Static libraries are fine, but they should be added to this plugin's build system.
LDFLAGS +=

# Add .cpp files to the build
SOURCES += $(wildcard src/*.cpp)

# Add files to the ZIP package when running `make dist`
# The compiled plugin and "plugin.json" are automatically added.
DISTRIBUTABLES += res
DISTRIBUTABLES += $(wildcard LICENSE*)
DISTRIBUTABLES += $(wildcard presets)

# Include the Rack plugin Makefile framework
include $(RACK_DIR)/plugin.mk

.PHONY: test-rumble-dsp
# The DSP tests are built twice: at -O2 and at -O0. Rack builds plugins as
# C++11, and at -O0 the compiler stops folding most static constexpr members
# into the code, so a member missing from src/rumble_constants.cpp usually fails
# the link here instead of only on the VCV Library build machines.
RUMBLE_TESTS := rumble_duck_range_test rumble_dynamics_test rumble_low_mono_test
RUMBLE_TEST_FLAGS := -std=c++11 -Isrc
test-rumble-dsp:
	@for opt in -O2 -O0; do \
		for test in $(RUMBLE_TESTS); do \
			echo "== $$test $$opt"; \
			$(CXX) $(RUMBLE_TEST_FLAGS) $$opt tests/$$test.cpp src/rumble_constants.cpp -o /tmp/$$test || exit 1; \
			/tmp/$$test || exit 1; \
		done; \
	done
	python3 tests/rumble_routing_test.py
