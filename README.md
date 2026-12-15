# BRUER

Modules for VCV Rack.

SEQ1 and RUMBLE are available in the [VCV Library](https://library.vcvrack.com/Bruer).

Source:
https://github.com/bruer80/bruer-vcv

Support development:
https://buymeacoffee.com/bruer

<img src="docs/seq1-panel.png" alt="SEQ1 panel" width="260">

## SEQ1

SEQ1 is a compact generative sequencer combining a Turing machine, an integrated quantizer and three Euclidean trigger generators.

### Features

* Turing machine inspired shift register
* Integrated note quantizer
* User-selectable scale
* Variable sequence length
* Octave range control
* Three Euclidean trigger outputs
* Independent Euclidean shifts
* Reset and Clear functions
* Optional V/Oct sample & hold: right-click the module and choose "V/Oct sample & hold" to sample the pitch only when Trigger 1, 2 or 3 fires (default: continuous)

### Controls

* Generate
* Length
* Scale
* Euclidean 1
* Euclidean 2
* Euclidean 3
* Shift 1
* Shift 2
* Shift 3
* Note selection

### Roadmap

Future ideas currently under consideration:

- CV control over Euclidean shifts
- SEQ1 expander
- Additional modulation inputs

### Credits

SEQ1 was developed using the VCV Rack SDK and draws inspiration from several open-source VCV Rack modules, including:

- VCV Quantizer
- RareBreeds Eugene
- Turing Machine-inspired sequencers from the VCV Rack ecosystem

Many thanks to the original developers for making their work available to the community.

## RUMBLE

RUMBLE is a sub bass processor: it builds clock-synced echoes of a kick drum, sends them through a stereo reverb and mixes the result back under the dry kick.

<img src="docs/rumble-panel.png" alt="RUMBLE panel" width="260">

### Features

* Three clock-synced taps of the kick input, 1, 2 and 3 steps after the hit, each with its own level
* Step length from a quarter-note clock (40–240 BPM), in sixteenths or triplets
* Stereo reverb on the taps, with decay and wet amount set by SPACE
* Light saturation and a 4-pole low-pass filter (COLOR) on the tap and reverb signal
* Ducking of the tap and reverb signal, triggered by the kick itself, with recovery time relative to the clock tempo
* Duck envelope output (0–10 V)
* Stereo-linked clipper with 4× oversampling
* Stereo-linked compressor (4:1, soft knee)
* Low frequencies kept mono: the side signal is high-passed at 200 Hz on the final output
* CV inputs for SPACE and COLOR (±5 V)

### Controls

* Steps 2, 3, 4: level of the tap 1, 2 and 3 steps after the kick (0–100 %, default 0)
* Space: reverb decay and wet amount; the taps are fully wet from 8 on the panel scale (the default position)
* Color: low-pass cutoff on the tap and reverb signal, from 100 Hz to 12 kHz (default fully open); the dry kick is not filtered
* Duck: recovery time of the ducking, from 0.3 to 1.8 beats (default 1 beat)
* Clip: clipper drive, from 0 to +18 dB; at 0 the clipper is bypassed
* Comp: compressor threshold, from 0 to −24 dBFS (10 V = 0 dBFS, default −6 dBFS)
* Clock switch: step length, 16THS (a quarter of the clock period) or TRIPLETS (a third of it)
* Kick input: mono kick audio; it is also the ducking trigger
* Clock input: quarter-note clock; the taps stay silent until two clock pulses have set the tempo
* Space CV, Color CV inputs: ±5 V; positive voltage moves the control towards its maximum, negative towards its minimum
* Duck Env output: 10 V at rest, falling towards 0 V while the tap and reverb signal is ducked
* Left, Right outputs: stereo mix of the dry kick and the processed signal
