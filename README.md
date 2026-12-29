# Ceramic Vowel Synth

What would it feel like to play a face? Imagine holding a bass note with one hand and turning a ceramic eye with the other. Somewhere inside the head, the bass starts trying to pronounce a vowel.

We're building that instrument together. **Alexia Vergès**, a ceramic artist and graduate of the École des Arts Décoratifs de Paris, is sculpting the head. I’m Arthur, and I’m working on its voice and the electronics that will eventually go inside it.

## Alexia’s heads

| Midnight blue | Pink head | Rabbit |
| :---: | :---: | :---: |
| ![Blue glazed head with tiny teeth](references/alexia-bleu.jpg) | ![Pink head with its mouth wide open](references/alexia-rose.jpg) | ![Rabbit ears and pink lips](references/alexia-lapin.jpg) |

Look at how little room the teeth take up in those enormous mouths. The eyes seem to be watching two different things at once. There’s something funny and slightly unsettling about them, and I’d love to hear a little of that in the voice.

These are three of Alexia’s pieces that inspired the project. The head we’re making for the instrument is still taking shape. While Alexia works on the clay, I’m trying out voices as VST3 plug-ins on my computer.

## Studio notes · December 2026

### Ceramic Follow: lending the head your synth

The early prototypes made their own sound. You could play a melody on a MIDI keyboard and advance through a string of invented syllables, one per note. Then I spent an afternoon running Serum through Vowel Blender and came away with a different question: what if you could plug any synth into the head and hear it speak in its own accent?

That’s the idea behind [Ceramic Follow](fx/). Play a short note twice, then slide up to a higher one. Each attack can start a little movement of the mouth. The slide can start another, even if you never lift your finger. The pitch relative to what you just played helps steer the vowel. Hold still and the gesture settles. You set the rhythm.

Four resonant filters shape the incoming sound into vowels. The head already moves between them with both hands off the controls. Here’s what the two eyes do in the version we keep coming back to:

| Eye | Knob | What to listen for |
| --- | --- | --- |
| Left | **Morph** | Repeat the same note as you turn it up. The mouth moves farther and faster through each vowel gesture. |
| Right | **Breath** | Hold a note and turn it up slowly. A breathy edge builds around the pitched sound. |

Breath is my favourite setting for the right eye so far, but I can sometimes hear the noise sitting on top of the synth as a separate layer. In **Breath II**, the vibration of the incoming note shapes the airflow. The next listening test is simple: does it sound like the same mouth is making both sounds?

### Ceramic Sine: how few tones can sound like a mouth?

An Andrew Huang and Undulae video led me to Philip Rubin’s sine-wave speech demonstrations. What caught my ear was how a handful of moving whistles could suddenly sound like someone talking.

[Ceramic Sine](sine/) is a separate experiment. Every sound you hear at its output comes from sine waves. I’m trying four ways of deciding where those waves should go:

| Mode | What it listens for |
| --- | --- |
| **Speech 1970s** | Follows up to three resonances in the input, the kind that give a vowel its identity. Each one gets a sine wave. |
| **Spectral** | Tracks up to sixteen individual tones in the sound, following their pitch and level. |
| **Ceramic** | Uses pitch, loudness and brightness to invent a mouth movement of its own. |
| **Hybrid** | Adds a sine wave at the detected pitch of the note to the Ceramic voice. |

The eyes get a different job here. On the left, **Articulation** controls how far the tones stray from their reference frequencies. On the right, **Harmonicity** pulls them towards whole-number multiples of the note’s pitch, whenever the plug-in can detect it.

I want to run the same bass line through Ceramic and Hybrid. Does adding the low note back make the melody easier to follow? And when I turn up Harmonicity, at what point do I stop hearing a mouth and start hearing a synth again?

### A tongue you can play

One of our earlier sketches gave the head a touch-sensitive tongue with three sensing zones. We’ve put it on hold while we find out how much expression we can get from the eyes alone.

[![Preview of the touch-sensitive tongue](references/Langue.png)](references/Langue-coupe.png)

[Cross-section](references/Langue-coupe.png) · [Wiring diagram](references/Langue-cablage.png)

## PCB — Work in progress

The goal is to unplug the computer. Our first [CERAMIC_01 board design](hardware/CERAMIC_01/) pairs a Teensy 4.1 with an audio board and two rotary encoders, one behind each eye. It also has connections for the tongue. We’ll revisit the design once we’ve settled on how the instrument plays.

![3D render of the CERAMIC_01 circuit board](hardware/CERAMIC_01/output/board_iso_final.png)

One decision has to wait until the clay is fired. We want to try a small speaker directly behind the mouth, then move it up into the hollow of the head. I’m curious how much of the voice the ceramic itself will give us.
