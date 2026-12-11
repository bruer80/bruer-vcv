#include "plugin.hpp"
#include "rumble_dsp.hpp"
#include "rumble_color.hpp"
#include "rumble_saturation.hpp"
#include "rumble_duck.hpp"
#include "rumble_reverb.hpp"
#include "rumble_low_mono.hpp"
#include "rumble_space_wet.hpp"
#include "rumble_clipper.hpp"
#include "rumble_compressor.hpp"
#include "rumble_controls.hpp"

struct DuckParamQuantity : engine::ParamQuantity {
	float getDisplayValue() override {
		return 100.f * bruer::StereoDuck::beatRatioForControl(getValue());
	}

	void setDisplayValue(float displayValue) override {
		if (!std::isfinite(displayValue))
			displayValue = 100.f * bruer::StereoDuck::kDefaultBeatRatio;
		setValue(bruer::StereoDuck::controlForBeatRatio(displayValue * 0.01f));
	}
};

struct Rumble : Module {
	enum ParamIds {
		STEP2_LEVEL_PARAM,
		STEP3_LEVEL_PARAM,
		STEP4_LEVEL_PARAM,
		SPACE_PARAM,
		COLOR_PARAM,
		CLOCK_MODE_PARAM,
		RESERVED_PARAM_6,
		DUCK_PARAM,
		CLIP_PARAM,
		COMP_THRESHOLD_PARAM,
		NUM_PARAMS
	};

	enum InputIds {
		KICK_INPUT,
		CLOCK_INPUT,
		COLOR_CV_INPUT,
		RESERVED_INPUT_3,
		RESERVED_INPUT_4,
		SPACE_CV_INPUT,
		NUM_INPUTS
	};

	enum OutputIds {
		LEFT_OUTPUT,
		RIGHT_OUTPUT,
		DUCK_ENV_OUTPUT,
		NUM_OUTPUTS
	};

	bruer::RumbleTapEngine tapEngine;
	bruer::StereoReverb reverb;
	bruer::StereoSoftSaturator saturator;
	bruer::StereoDuck duck;
	bruer::StereoLowPass4Pole colorFilter;
	bruer::StereoLowMono lowMono;
	bruer::StereoSpaceWetLevel spaceWetLevel;
	bruer::StereoLinkedClipper4x clipper;
	bruer::StereoLinkedCompressor compressor;

	Rumble() {
		config(NUM_PARAMS, NUM_INPUTS, NUM_OUTPUTS);

		configParam(STEP2_LEVEL_PARAM, 0.f, 1.f, 0.f, "Step 2 level", "%", 0.f, 100.f);
		configParam(STEP3_LEVEL_PARAM, 0.f, 1.f, 0.f, "Step 3 level", "%", 0.f, 100.f);
		configParam(STEP4_LEVEL_PARAM, 0.f, 1.f, 0.f, "Step 4 level", "%", 0.f, 100.f);
		configParam(SPACE_PARAM, 0.f, 0.5f, 0.4f, "Space", "%", 0.f, 100.f);
		configParam(COLOR_PARAM, 0.f, 1.f, 1.f, "Color", "%", 0.f, 100.f);
		configSwitch(CLOCK_MODE_PARAM, 0.f, 1.f, 0.f, "Clock mode", {"16THS", "TRIPLETS"});
		auto* duckQuantity = configParam<DuckParamQuantity>(
			DUCK_PARAM, 0.f, 1.f, bruer::StereoDuck::kDefaultControl, "Duck recovery", "%");
		duckQuantity->displayPrecision = 3;
		configParam(CLIP_PARAM, 0.f, 1.f, 0.f, "Clip drive", " dB", 0.f, bruer::StereoLinkedClipper4x::kMaxDriveDb);
		auto* compThreshold = configParam(COMP_THRESHOLD_PARAM, 0.f, 1.f,
			1.f - bruer::StereoLinkedCompressor::kDefaultThresholdControl, "Compressor threshold", " dBFS", 0.f, -24.f);
		compThreshold->displayPrecision = 3;

		configInput(KICK_INPUT, "Kick audio");
		configInput(CLOCK_INPUT, "Quarter-note clock");
		configInput(COLOR_CV_INPUT, "Color cutoff CV");
		configInput(SPACE_CV_INPUT, "Space CV");
		configOutput(LEFT_OUTPUT, "Left audio");
		configOutput(RIGHT_OUTPUT, "Right audio");
		configOutput(DUCK_ENV_OUTPUT, "Duck envelope CV");

		tapEngine.configureSampleRate(48000.f);
		duck.configureSampleRate(48000.f);
		colorFilter.configureSampleRate(48000.f);
		lowMono.configureSampleRate(48000.f);
		spaceWetLevel.configureSampleRate(48000.f);
		spaceWetLevel.reset(params[SPACE_PARAM].getValue());
		clipper.configureSampleRate(48000.f);
		compressor.configureSampleRate(48000.f);
	}

	void onSampleRateChange(const SampleRateChangeEvent& e) override {
		tapEngine.configureSampleRate(e.sampleRate);
		reverb.configureSampleRate(e.sampleRate);
		duck.configureSampleRate(e.sampleRate);
		colorFilter.configureSampleRate(e.sampleRate);
		lowMono.configureSampleRate(e.sampleRate);
		spaceWetLevel.configureSampleRate(e.sampleRate);
		clipper.configureSampleRate(e.sampleRate);
		compressor.configureSampleRate(e.sampleRate);
	}

	void onReset(const ResetEvent& e) override {
		Module::onReset(e);
		tapEngine.reset();
		reverb.reset();
		duck.reset();
		colorFilter.reset();
		lowMono.reset();
		spaceWetLevel.reset(params[SPACE_PARAM].getValue());
		clipper.reset();
		compressor.reset();
	}

	void process(const ProcessArgs& args) override {
		const float levels[3] = {
			params[STEP2_LEVEL_PARAM].getValue(),
			params[STEP3_LEVEL_PARAM].getValue(),
			params[STEP4_LEVEL_PARAM].getValue()
		};
		const float kickDry = inputs[KICK_INPUT].getVoltage();
		const bruer::RumbleTapEngine::Output taps = tapEngine.process(
			kickDry,
			inputs[CLOCK_INPUT].getVoltage(),
			levels,
			params[CLOCK_MODE_PARAM].getValue() < 0.5f ? 4u : 3u
		);
		const float space = bruer::StereoSpaceWetLevel::spaceFromCv(
			params[SPACE_PARAM].getValue(), inputs[SPACE_CV_INPUT].getVoltage());
		const float tapSum = taps.tapSum();
		const float spaceWetGain = spaceWetLevel.process(space);
		const float dryTapGain = 1.f - spaceWetGain;
		const float wetReverbGain = spaceWetGain;
		const bruer::StereoReverb::Output wet = reverb.process(tapSum, space);
		const float rumbleBusLeft = tapSum * dryTapGain + wet.left * wetReverbGain;
		const float rumbleBusRight = tapSum * dryTapGain + wet.right * wetReverbGain;
		const bruer::StereoSoftSaturator::Output saturated = saturator.process(
			rumbleBusLeft, rumbleBusRight, reverb.smoothedSpace());
		const float knob = params[COLOR_PARAM].getValue();
		const float rawColorCv = inputs[COLOR_CV_INPUT].getVoltage();
		const float colorCv = std::isfinite(rawColorCv)
			? std::max(-5.f, std::min(5.f, rawColorCv))
			: 0.f;
		const float normalizedColorCv = colorCv * 0.2f;
		const float colorControl = normalizedColorCv >= 0.f
			? knob + normalizedColorCv * (1.f - knob)
			: knob + normalizedColorCv * knob;
		const bruer::StereoLowPass4Pole::Output colored = colorFilter.process(saturated.left, saturated.right, colorControl);
		const float duckControl = params[DUCK_PARAM].getValue();
		const float gDuck = duck.process(kickDry, duckControl, tapEngine.estimatedBeatSeconds());
		const float duckEnvOut = bruer::StereoDuck::duckGainToEnvelopeVolts(gDuck);
		const float mixLeft = taps.kickDry + colored.left * gDuck;
		const float mixRight = taps.kickDry + colored.right * gDuck;
		const bruer::StereoLinkedClipper4x::Output clipped = clipper.process(
			mixLeft, mixRight, params[CLIP_PARAM].getValue());
		const bruer::StereoLinkedCompressor::Output compressed = compressor.process(
			clipped.left, clipped.right, 1.f - params[COMP_THRESHOLD_PARAM].getValue());
		const bruer::StereoLowMono::Output finalMono = lowMono.process(compressed.left, compressed.right);
		outputs[LEFT_OUTPUT].setVoltage(finalMono.left);
		outputs[RIGHT_OUTPUT].setVoltage(finalMono.right);
		outputs[DUCK_ENV_OUTPUT].setVoltage(duckEnvOut);
	}
};

struct RumbleWidget : ModuleWidget {
	RumbleWidget(Rumble* module) {
		setModule(module);
		setPanel(APP->window->loadSvg(asset::plugin(pluginInstance, "res/rumble.svg")));

		// Steps: slider widget is 8 x 20 mm, centred on the travel at y = 38.0
		addParam(createParamCentered<RumbleSlider>(mm2px(Vec(9.5f, 38.0f)), module, Rumble::STEP2_LEVEL_PARAM));
		addParam(createParamCentered<RumbleSlider>(mm2px(Vec(22.5f, 38.0f)), module, Rumble::STEP3_LEVEL_PARAM));
		addParam(createParamCentered<RumbleSlider>(mm2px(Vec(35.5f, 38.0f)), module, Rumble::STEP4_LEVEL_PARAM));

		// Duck envelope output, moved to the upper section next to DUCK
		addOutput(createOutputCentered<PJ301MPort>(mm2px(Vec(49.8f, 36.0f)), module, Rumble::DUCK_ENV_OUTPUT));

		addParam(createParamCentered<RumbleKnob>(mm2px(Vec(11.2f, 61.6f)), module, Rumble::SPACE_PARAM));
		addParam(createParamCentered<RumbleKnob>(mm2px(Vec(30.48f, 61.6f)), module, Rumble::COLOR_PARAM));
		addParam(createParamCentered<RumbleKnob>(mm2px(Vec(49.8f, 61.6f)), module, Rumble::DUCK_PARAM));

		addParam(createParamCentered<RumbleKnob>(mm2px(Vec(11.2f, 88.4f)), module, Rumble::CLIP_PARAM));
		addParam(createParamCentered<RumbleKnob>(mm2px(Vec(30.48f, 88.4f)), module, Rumble::COMP_THRESHOLD_PARAM));
		addParam(createParamCentered<RumbleSwitch>(mm2px(Vec(49.8f, 89.2f)), module, Rumble::CLOCK_MODE_PARAM));

		addInput(createInputCentered<PJ301MPort>(mm2px(Vec(7.1f, 113.4f)), module, Rumble::KICK_INPUT));
		addInput(createInputCentered<PJ301MPort>(mm2px(Vec(15.7f, 113.4f)), module, Rumble::CLOCK_INPUT));
		addInput(createInputCentered<PJ301MPort>(mm2px(Vec(26.18f, 113.4f)), module, Rumble::SPACE_CV_INPUT));
		addInput(createInputCentered<PJ301MPort>(mm2px(Vec(34.78f, 113.4f)), module, Rumble::COLOR_CV_INPUT));
		addOutput(createOutputCentered<PJ301MPort>(mm2px(Vec(45.26f, 113.4f)), module, Rumble::LEFT_OUTPUT));
		addOutput(createOutputCentered<PJ301MPort>(mm2px(Vec(53.86f, 113.4f)), module, Rumble::RIGHT_OUTPUT));
	}
};

Model* modelRumble = createModel<Rumble, RumbleWidget>("RUMBLE");
