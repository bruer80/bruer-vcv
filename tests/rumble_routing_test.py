from pathlib import Path


source = Path(__file__).resolve().parents[1] / "src" / "Rumble.cpp"
text = source.read_text(encoding="utf-8")

input_enum = text.split("enum InputIds {", 1)[1].split("};", 1)[0]
input_ids = [line.strip().rstrip(",") for line in input_enum.splitlines() if line.strip()]
expected_input_ids = [
    "KICK_INPUT", "CLOCK_INPUT", "COLOR_CV_INPUT", "RESERVED_INPUT_3",
    "RESERVED_INPUT_4", "SPACE_CV_INPUT", "NUM_INPUTS",
]
if input_ids != expected_input_ids:
    raise SystemExit(f"FAIL: input IDs changed or old DUCK CV slot was reused: {input_ids}")
output_enum = text.split("enum OutputIds {", 1)[1].split("};", 1)[0]
output_ids = [line.strip().rstrip(",") for line in output_enum.splitlines() if line.strip()]
if output_ids != ["LEFT_OUTPUT", "RIGHT_OUTPUT", "DUCK_ENV_OUTPUT", "NUM_OUTPUTS"]:
    raise SystemExit(f"FAIL: output IDs changed or DUCK ENV OUT lost its output slot: {output_ids}")
if "DUCK_CV_INPUT" in text or "DUCK CV" in text:
    raise SystemExit("FAIL: DUCK CV remains in source or widget")
if "configInput(SPACE_CV_INPUT, \"Space CV\")" not in text:
    raise SystemExit("FAIL: SPACE CV input is not registered")
if "spaceFromCv(\n\t\t\tparams[SPACE_PARAM].getValue(), inputs[SPACE_CV_INPUT].getVoltage())" not in text:
    raise SystemExit("FAIL: SPACE CV does not modulate SPACE parameter")
if "params[DUCK_PARAM].getValue();" not in text:
    raise SystemExit("FAIL: DUCK knob is not passed directly to the existing detector")
if "duckGainToEnvelopeVolts(gDuck)" not in text or "setVoltage(duckEnvOut)" not in text:
    raise SystemExit("FAIL: DUCK ENV OUT is not derived from the applied gDuck")
if "configOutput(DUCK_ENV_OUTPUT, \"Duck envelope CV\")" not in text:
    raise SystemExit("FAIL: DUCK ENV OUT output label is missing")
if "KICK ENV OUT" in text:
    raise SystemExit("FAIL: old KICK ENV OUT wording is still in the source")
if "createOutputCentered<PJ301MPort>(mm2px(Vec(49.8f, 36.0f)), module, Rumble::DUCK_ENV_OUTPUT)" not in text:
    raise SystemExit("FAIL: DUCK ENV OUT widget is missing or not in the upper section")
process_start = text.index("void process(const ProcessArgs& args) override")
process_end = text.index("\n\t}\n};\n\nstruct RumbleWidget", process_start)
body = text[process_start:process_end]

markers = {
    "duck detector reads original kick": "duck.process(kickDry, duckControl, tapEngine.estimatedBeatSeconds())",
    "dry kick is summed with ducked wet": "taps.kickDry + colored.left * gDuck",
    "both channels have ducked wet mixed with dry": "taps.kickDry + colored.right * gDuck",
    "clipper processes complete mix": "clipper.process(\n\t\t\tmixLeft, mixRight",
    "compressor follows clipper": "compressor.process(\n\t\t\tclipped.left, clipped.right",
    "Low Mono follows compressor on L/R mix": "lowMono.process(compressed.left, compressed.right)",
    "outputs use Low Mono result": "setVoltage(finalMono.left)",
    "Right output uses Low Mono right channel": "setVoltage(finalMono.right)",
}
positions = {}
for label, marker in markers.items():
    if marker not in body:
        raise SystemExit(f"FAIL: {label}; missing source expression: {marker}")
    positions[label] = body.index(marker)

ordered = [
    "duck detector reads original kick",
    "dry kick is summed with ducked wet",
    "both channels have ducked wet mixed with dry",
    "clipper processes complete mix",
    "compressor follows clipper",
    "Low Mono follows compressor on L/R mix",
    "outputs use Low Mono result",
    "Right output uses Low Mono right channel",
]
if [positions[name] for name in ordered] != sorted(positions[name] for name in ordered):
    raise SystemExit("FAIL: RUMBLE DSP stages are not in the required order")
if "setVoltage(compressed." in body:
    raise SystemExit("FAIL: direct output bypasses final Low Mono")
if "lowMono.process(colored." in body or "lowMono.process(\n\t\t\tcolored." in body:
    raise SystemExit("FAIL: Low Mono still processes only the wet branch")

print("PASS CV/ENV IDs, SPACE CV routing, no DUCK CV, and DUCK ENV OUT from gDuck")
print("PASS routing: dry bypasses DUCK; full mix -> CLIP -> COMP -> LOW MONO -> outputs")
