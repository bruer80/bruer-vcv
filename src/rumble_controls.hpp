#pragma once

#include "plugin.hpp"

/** BRUER RUMBLE controls. Vintage faces drawn as SVG (see res/); the 0-10
 * scale, ticks and all labels live in the panel SVG, not in code. */
struct RumbleKnob : app::SvgKnob {
	RumbleKnob() {
		minAngle = -0.75f * M_PI;
		maxAngle = 0.75f * M_PI;
		setSvg(Svg::load(asset::plugin(pluginInstance, "res/rumble_knob.svg")));
	}
};

/** Vertical slider: 8 x 20 mm track widget, handle travel 17.8 mm to 2.2 mm from the widget top. */
struct RumbleSlider : app::SvgSlider {
	RumbleSlider() {
		setBackgroundSvg(Svg::load(asset::plugin(pluginInstance, "res/rumble_slider_track.svg")));
		setHandleSvg(Svg::load(asset::plugin(pluginInstance, "res/rumble_slider_cap.svg")));
		setHandlePosCentered(math::Vec(11.81f, 52.56f), math::Vec(11.81f, 6.50f));
	}
};

/** Two-position toggle: frame 0 lever down (16THS), frame 1 lever up (TRIPLETS). */
struct RumbleSwitch : app::SvgSwitch {
	RumbleSwitch() {
		addFrame(Svg::load(asset::plugin(pluginInstance, "res/rumble_switch_0.svg")));
		addFrame(Svg::load(asset::plugin(pluginInstance, "res/rumble_switch_1.svg")));
		shadow->visible = false;
	}
};
