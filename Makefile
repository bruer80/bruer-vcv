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
test-rumble-dsp:
	$(CXX) -std=c++11 -O2 -Isrc tests/rumble_duck_range_test.cpp -o /tmp/rumble_duck_range_test
	/tmp/rumble_duck_range_test
	$(CXX) -std=c++11 -O2 -Isrc tests/rumble_dynamics_test.cpp -o /tmp/rumble_dynamics_test
	/tmp/rumble_dynamics_test
	$(CXX) -std=c++11 -O2 -Isrc tests/rumble_low_mono_test.cpp -o /tmp/rumble_low_mono_test
	/tmp/rumble_low_mono_test
	python3 tests/rumble_routing_test.py
