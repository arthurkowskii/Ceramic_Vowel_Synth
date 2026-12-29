# Ceramic Vowel Synth

Ceramic Vowel Synth is an experimental audio instrument built around a hollow ceramic head. The current research focuses on how pitch, amplitude and spectral changes in an incoming signal can drive vowel articulation in real time.

The proposed instrument has two rotary controls built into the eyes and a loudspeaker inside the head. Two VST3 prototypes currently serve as a test environment for the synthesis methods and control mappings.

**Alexia Vergès**, a ceramic artist and graduate of the École des Arts Décoratifs de Paris, is developing the sculpture. **Arthur** is developing the audio processing and electronics.

## Sculptural references

| Midnight blue | Pink head | Rabbit |
| :---: | :---: | :---: |
| ![Blue glazed head with tiny teeth](references/alexia-bleu.jpg) | ![Pink head with its mouth wide open](references/alexia-rose.jpg) | ![Rabbit ears and pink lips](references/alexia-lapin.jpg) |

These three works by Alexia Vergès illustrate the facial proportions that informed the instrument design, particularly the asymmetric eyes and large mouth opening. The sculpture intended for the instrument is still in progress.

## Audio research · December 2026

Early prototypes used MIDI note events to trigger successive syllables. The current prototypes derive articulation directly from the audio input. This allows us to study how repeated notes, sustained tones and legato transitions affect vowel movement without an external clock or a predefined syllable sequence.

### Ceramic Follow: formant filtering

[Ceramic Follow](fx/) processes the input through four resonant filters. Their centre frequencies follow a trajectory in a two-dimensional vowel space. The horizontal axis represents tongue position from front to back, and the vertical axis represents mouth opening.

For monophonic signals, relative pitch helps determine the target vowel. An attack, a repeated note or a pitch transition can trigger a brief movement towards that target. On a sustained note, the movement settles. This distinction allows a change in pitch to produce a new articulation even without a new amplitude onset.

The reference configuration uses the following control mapping:

| Eye | Parameter | Effect |
| --- | --- | --- |
| Left | **Morph** | Increasing the value increases the extent and speed of each movement through vowel space. |
| Right | **Breath** | Controls the level of the noise component used to simulate aspiration. |

In preliminary listening, the noise introduced by **Breath** was sometimes perceptible as a separate layer. An alternative mapping, **Breath II**, modulates the noise with the vibration of the source. A listening comparison at matched levels is planned to assess whether this improves perceptual integration.

### Ceramic Sine: sinusoidal resynthesis

Philip Rubin’s sine-wave speech demonstrations motivated a second approach. In sine-wave speech, a small number of time-varying sinusoids approximate the trajectories of speech resonances. The project explores how much vowel identity and melodic information these trajectories can convey when the input is a musical signal.

[Ceramic Sine](sine/) synthesises its entire output from sine waves. Four modes determine their frequencies and amplitudes:

| Mode | Method |
| --- | --- |
| **Speech 1970s** | Uses linear predictive coding (LPC) to estimate up to three resonances and assigns a sinusoid to each. |
| **Spectral** | Tracks the frequencies and amplitudes of up to 16 spectral partials. |
| **Ceramic** | Generates synthetic formant trajectories from input pitch, level and spectral brightness. |
| **Hybrid** | Adds a sinusoid at the estimated fundamental frequency to the Ceramic output. |

| Eye | Parameter | Effect |
| --- | --- | --- |
| Left | **Articulation** | Scales frequency deviations from mode-specific reference values. At 50%, the trajectories retain their original extent. |
| Right | **Harmonicity** | When pitch detection succeeds, shifts each sinusoid towards the nearest positive integer multiple of the estimated fundamental frequency. |

**Preliminary bench test.** On a synthetic vowel with target resonances at 500, 1,500 and 2,600 Hz, the Speech mode produced peaks at approximately 530, 1,502 and 2,602 Hz. This single test checks frequency tracking on a controlled signal. Vowel recognition and speech intelligibility remain untested.

The next listening comparison will use the same bass line in Ceramic and Hybrid modes to assess the contribution of the fundamental to melodic clarity. A separate test will vary Harmonicity while keeping Articulation fixed to assess changes in perceived vowel identity.

## Tactile interface

An earlier design included a tongue with three capacitive sensing zones. Development is on hold while we evaluate the range of articulation available with the two rotary controls alone.

[![Preview of the touch-sensitive tongue](references/Langue.png)](references/Langue-coupe.png)

[Cross-section](references/Langue-coupe.png) · [Wiring diagram](references/Langue-cablage.png)

## PCB — Work in progress

The [CERAMIC_01 board](hardware/CERAMIC_01/) is designed for standalone operation using a Teensy 4.1, an SGTL5000 audio board and two rotary encoders. The current revision also includes an FDC1004 capacitance converter for the tongue electrodes. The audio prototypes currently run on a computer. Embedded processing and mechanical integration remain to be validated.

![3D render of the CERAMIC_01 circuit board](hardware/CERAMIC_01/output/board_iso_final.png)

## Acoustic testing

Once the sculpture has been fired, we plan to compare two loudspeaker positions: directly behind the mouth and near the top of the cavity. Using the same speaker and input signal in both positions will help isolate the effect of placement on the sound radiated through the mouth.
