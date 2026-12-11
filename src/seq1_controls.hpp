#pragma once

#include "plugin.hpp"
#include "rumble_controls.hpp"

/** SEQ1 vintage controls: a smaller version of the RUMBLE knob (11 mm), with
 * the same +-135 degree travel as the scale drawn on the panel. */
struct SeqKnob : app::SvgKnob {
	SeqKnob() {
		minAngle = -0.75f * M_PI;
		maxAngle = 0.75f * M_PI;
		setSvg(Svg::load(asset::plugin(pluginInstance, "res/seq1_knob.svg")));
	}
};

/** Same slider as RUMBLE (8 x 20 mm track, 17.8 mm to 2.2 mm handle travel). */
struct SeqSlider : RumbleSlider {};
