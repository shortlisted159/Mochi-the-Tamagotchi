# Mochi's voice

Every line Mochi says is a short clip baked into the firmware (`firmware/mochi/mochi_voice.h`), so it plays instantly with no internet.

## How a clip is made

1. **Speech**: [Kokoro-82M](https://huggingface.co/hexgrad/Kokoro-82M) (through `kokoro-onnx`, voice `af_heart`) says the line. Tricky words are given as exact phonemes (`ph:` in the line list), so "Mochi" is "mo-chee" and "Hmm" is a hum, not "humm".
2. **Baby-robot shaping**: the [WORLD vocoder](https://github.com/mmorise/World) (`pyworld`) splits the speech into pitch, voice timbre and breath, then:
   - shifts the formants up for a smaller, rounder voice (`alpha`),
   - moves the pitch to about 410 Hz and widens the melody for baby-talk bounce (`median`, `expand`),
   - caps squeaky peaks so it stays cute, not shrill (`cap`),
   - adds a faint electronic glow that follows the pitch and soft robot bloops (`glow`, `mech`).
3. **For the speaker**: resampled to 16 kHz, a gentle high-pass for the small speaker, trimmed, and stored as 8-bit mu-law.

Some sounds are designed rather than spoken: the purr-hum, "hmm", giggles, the yawn, crying, and the bath, shake, crunch and boing effects.

## Run it

```
pip install -r requirements.txt
mkdir models   # put the two Kokoro files here, named kokoro.onnx and voices.bin
               # (kokoro-v1.0.int8.onnx and voices-v1.0.bin from the kokoro-onnx model releases)
python3 cute.py bx out_bx            # every clip in the "bx" voice, as .wav and .ulaw in out_bx/
python3 cute.py bx out_bx HELLO,YUM  # just these clips
python3 mkheader.py out_bx v4.1 ../firmware/mochi/src/voices/classic.h
```

Set `KOKORO_DIR` to keep the model files somewhere else.

**The four voices in the firmware**: `bx` (called classic), `toddler`, `soft` and `bouncy`. To rebuild one: `python3 cute.py toddler out_t`, then `python3 mkheader.py out_t v4.1 ../firmware/mochi/src/voices/toddler.h`. After adding a line, rebuild all four so their lists match.

**Older voices**: `bx` is the original. `bx_low` and `bx_high` are the same a little lower or higher. The others (`cute`, `tinier`, `baby`, `bot` and friends) are earlier experiments.

**Lines**: the `CLIPS` list in `cute.py` holds every line: its id, a label, when Mochi says it, the text, and how its melody is shaped. Add a line there, generate, rebuild the header, and use it in the sketch as `talk(SND_<ID>)`.
