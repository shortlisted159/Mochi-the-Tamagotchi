# Mochi's cute voice, v2: Kokoro neural TTS -> WORLD vocoder (pitch, voice size and timing shaped separately)
import sys, os, re, json, numpy as np, soundfile as sf, pyworld as pw
from scipy.signal import resample_poly, butter, sosfilt
FS = 24000; FP = 5.0                      # sample rate of the TTS, WORLD frame period in ms
P = "ph:"
# ---------------------------------------------------------------- voices
VOICES = {   # alpha = voice size (formant shift), median = average pitch Hz, expand = how bouncy, tempo = speed
  "cute":   dict(alpha=1.38, median=590, expand=1.55, tempo=1.06, robot=0),
  "tinier": dict(alpha=1.52, median=720, expand=1.7,  tempo=1.12, robot=0),
  "robot":  dict(alpha=1.38, median=590, expand=1.3,  tempo=1.06, robot=1),
  # little robot: a cute voice run through a vocoder (electronic voice), notes snapped, a bit of digital grit, motor whirs
  # baby robot: lower and rounder (not shrill), steady pitch (no warble), a soft electronic glow, gentle bloops
  "baby_soft": dict(alpha=1.16, median=370, expand=1.6, tempo=0.95, robot=0, baby=dict(cs=.75, glow=.16, mech=.30)),
  "baby":      dict(alpha=1.20, median=410, expand=1.6, tempo=0.95, robot=0, baby=dict(cs=.75, glow=.16, mech=.30)),
  "baby_high": dict(alpha=1.25, median=450, expand=1.6, tempo=0.95, robot=0, baby=dict(cs=.75, glow=.16, mech=.30)),
  # expressive baby robot: same lower, rounder voice, but big baby-talk pitch swings kept; only squeaky peaks are capped
  "bx_low":  dict(alpha=1.16, median=370, expand=1.9, tempo=1.0, robot=0, baby=dict(cs=1.0, glow=.12, mech=.30, cap=650, sm=0, apk=.85)),
  "bx":      dict(alpha=1.20, median=410, expand=1.9, tempo=1.0, robot=0, baby=dict(cs=1.0, glow=.12, mech=.30, cap=720, sm=0, apk=.85)),
  "bx_high": dict(alpha=1.25, median=450, expand=1.9, tempo=1.0, robot=0, baby=dict(cs=1.0, glow=.12, mech=.30, cap=780, sm=0, apk=.85)),
  # v4 options. mix = which Kokoro voices are blended, kid = little-kid speech (r becomes w, th becomes f)
  "toddler": dict(alpha=1.24, median=385, expand=1.7, tempo=.90, robot=0, mix=dict(af_heart=.5, zf_xiaoyi=.5), kid=True, baby=dict(cs=1.0, glow=.05, mech=0, cap=640, sm=0, apk=.95)),
  "soft":    dict(alpha=1.20, median=345, expand=1.6, tempo=.92, robot=0, mix=dict(af_heart=.6, af_nicole=.4), kid=True, baby=dict(cs=1.0, glow=.06, mech=.18, cap=580, sm=0, apk=1.0)),
  "bouncy":  dict(alpha=1.22, median=420, expand=2.0, tempo=1.02, robot=0, mix=dict(af_bella=.5, jf_nezumi=.5), kid=False, baby=dict(cs=1.0, glow=.10, mech=.25, cap=700, sm=0, apk=.85)),
  "bot_light":  dict(alpha=1.3, median=520, expand=1.4, tempo=1.05, robot=0, rb=dict(quant=.6, voc=.4, crush=.10, ring=.0, mech=.8)),
  "bot":        dict(alpha=1.3, median=520, expand=1.4, tempo=1.05, robot=0, rb=dict(quant=1., voc=.65, crush=.18, ring=.12, mech=1.)),
  "bot_full":   dict(alpha=1.3, median=520, expand=1.4, tempo=1.05, robot=0, rb=dict(quant=1., voc=.88, crush=.28, ring=.22, mech=1.2)),
}
# ---------------------------------------------------------------- lines
# id, label, when, source text (ph: = exact pronunciation), mode, options
#   nat: natural melody made bouncier.  segs: a pitch shape per voiced syllable, in semitones above/below the voice's pitch
C = lambda *pts: list(pts)
CLIPS = [
 ("HELLO","Hello","First wake-up after power on", P+"hˈaɪ! aɪm mˈoʊtʃi!","nat",{}),
 ("HI","Hi!","Sees you after a while", P+"hˈaɪ!","segs",dict(c=[C((0,2),(.45,8),(1,4))],stretch=1.5)),
 ("OHHI","Oh, hi!","Woken up by your touch", "Oh, hi there!","nat",{}),
 ("BOOP","Boop","One tap", "Boop!","segs",dict(c=[C((0,0),(1,8))])),
 ("HEE","Hee","One tap (variant)", P+"hˈiː!","segs",dict(c=[C((0,7),(1,11))])),
 ("HAPPY","Yay","Happy", "Yay!","segs",dict(c=[C((0,3),(.4,10),(1,6))],stretch=1.2)),
 ("EXCITED","Wheee","Excited", "Wheee!","segs",dict(c=[C((0,2),(.55,13),(1,10))],stretch=1.9)),
 ("GIGGLE","Giggle","Three or more taps", "","giggle",{}),
 ("LOVE","Love you","Love", "Love you!","segs",dict(c=[C((0,2),(.35,6),(.6,9),(1,3))],stretch=1.15)),
 ("HUM","Happy hum","When you stroke the screen", "","hum",{}),
 ("NICE","So nice","When you stroke the screen", "","nice",{}),
 ("TEEHEE","Tee-hee","Wink", "Tee-hee!","segs",dict(c=[C((0,6),(1,8)),C((0,10),(1,4))])),
 ("EEP","Eep","Shy", "Eep!","segs",dict(c=[C((0,8),(1,12))])),
 ("HMM","Hmm?","Curious", "","hmm",{}),
 ("HUH","Huh?","Confused", "Huh?","segs",dict(c=[C((0,0),(1,8))],stretch=1.2)),
 ("OH","Oh!","Surprised", "Oh!","segs",dict(c=[C((0,2),(.3,10),(1,7))])),
 ("WHOA","Whoa!","Shaking for the 8-ball", "Whoa!","segs",dict(c=[C((0,3),(.35,11),(1,2))],stretch=1.3)),
 ("EEK","Eek!","Scared", "Eek!","segs",dict(c=[C((0,10),(1,15))])),
 ("HEHHEH","Heh heh","Smug", "Heh heh.","segs",dict(c=[C((0,2),(1,-1)),C((0,4),(1,-2))])),
 ("AWW","Aww","Sad", P+"ˈɔːː...","segs",dict(c=[C((0,4),(.3,6),(1,-3))],stretch=1.6,wobble=(0.25,5.5))),
 ("WAAH","Waaah","Crying", "","cry",{}),
 ("HMPH","Hmph!","Grumpy", "","hmph",{}),
 ("HEY","Hey, stop poking!","Too many taps", "Hey! Stop poking me!","nat",{}),
 ("DIZZY","So dizzy","After a shake", "Whoa... so dizzy...","nat",dict(wobble=(0.6,3.5))),
 ("HUNGRY","I'm hungry","Hungry", "I'm hungry...","nat",dict(shift=-1,tempo=0.9)),
 ("NOM","Nom nom","Eating", "Nom nom nom! Yummy!","nat",dict(shift=1,expand=1.8)),
 ("YAWN","Yawn","Tired or waking up", "","yawn",{}),
 ("NIGHT","Night night","Falling asleep", "Night night...","nat",dict(shift=-2,tempo=0.85,breathy=0.25)),
 ("SPARKLY","Sparkly","After a bath", "Sparkly clean!","nat",{}),
 ("DONE","Yay, done","Ticking a to-do", "Yay, done!","nat",{}),
 ("ADDED","Added","New to-do from the app", "Added it!","nat",{}),
 ("MSG","Message","A note from your phone", "You got a message!","nat",{}),
 ("REMIND","Reminder","A reminder", "Reminder!","nat",{}),
 ("WATER","Water","Water nudge", "Time to drink some water!","nat",{}),
 ("STRETCH","Stretch","Stretch nudge", "Time to stretch!","nat",{}),
 ("TIMEUP","Time's up","Timer done", "Time's up!","nat",{}),
 ("FOCUSDONE","Break time","Focus session done", "Great job! Break time!","nat",{}),
 ("BREAKOVER","Let's go","Break is over", "Break's over! Let's go!","nat",{}),
 ("BDAY","Happy birthday","Birthdays", "Happy birthday!","nat",{}),
 ("WAKEUP","Wakey wakey","Alarm", "Wakey wakey!","segs",dict(c=[C((0,8),(1,8)),C((0,3),(1,3)),C((0,8),(1,8)),C((0,3),(1,1))])),
 ("IWIN","I win","Mochi wins a game", "I win! Yay!","nat",dict(shift=1,expand=1.8)),
 ("YOUWIN","You win","You win a game", "You win! Good job!","nat",{}),
 ("TIE","Same","Rock-paper-scissors tie", "Same same!","nat",dict(expand=1.8)),
 ("GO","Go","Reflex game start", "Go!","segs",dict(c=[C((0,7),(1,10))])),
 ("FAST","So fast","New reflex record", "Wow, so fast!","nat",dict(expand=1.8)),
 ("TOOSOON","Too soon","Tapped too early", "Too soon! Hehe.","nat",{}),
 ("BATH","Bath time","Starting a bath", "Bath time!","nat",{}),
 ("AHH","So warm","In the shower", "Ahh... so warm.","nat",dict(shift=-1,breathy=0.15)),
 ("FOOD","Ooh, food","Food arrives", "Ooh, food!","nat",{}),
 ("NOMS","Nom nom nom","Taking bites", "Nom nom nom!","nat",dict(expand=2.0)),
 ("YUM","So yummy","After eating", "So yummy!","nat",dict(expand=2.0)),
 ("MUSIC","Music time","Music starts", "Music time!","nat",{}),
 ("LALA","La la la","Singing along to music", "La la la!","segs",dict(c=[C((0,5),(1,5)),C((0,8),(1,8)),C((0,3),(.5,7),(1,10))])),
 ("NOWIFI","No Wi-Fi","Music needs Wi-Fi", "Hmm, no Wi-Fi!","nat",{}),
 ("LISTEN","Yes?","Listening for your command", "Yes?","segs",dict(c=[C((0,2),(.5,4),(1,10))],stretch=1.3)),
 ("OKAY","Okay","Doing what you asked", "Okay!","nat",dict(expand=1.9)),
 ("HEREYOUGO","Here you go","Showing you something", "Here you go!","nat",{}),
 ("DIDNTGET","Say again?","Did not catch that", "Hmm? Say that again?","nat",{}),
 ("IMFINE","I'm great","You asked how Mochi is", "I'm great! Thank you!","nat",dict(expand=1.9)),
 ("TIMERSET","Timer set","Timer by voice", "Timer set!","nat",{}),
 ("LETSDANCE","Let's dance","Dancing", "Let's dance!","nat",dict(expand=2.0)),
 ("LOVETOO","Love you too","You said I love you", "I love you too!","nat",dict(expand=1.9)),
 ("THANKS","Thank you","Praise", "Thank you!","nat",dict(expand=1.9)),
 ("CANTHEAR","Can't hear","Voice is not available", "Oops, I can't hear right now.","nat",{}),
 ("FXBUB","Bubbles","Sound: bath bubbles", "","fxbub",{}),
 ("FXSHAKE","Shake off","Sound: shaking off water", "","fxshake",{}),
 ("FXCRUNCH","Crunch","Sound: a crunchy bite", "","fxcrunch",{}),
 ("FXBOING","Boing","Sound: food drops in", "","fxboing",{}),
 # live chat: play THINK or GOODQ while the answer is on its way
 ("THINK","Hmm, let me think","Chat: waiting for the answer", "Hmm, let me think!","nat",{}),
 ("GOODQ","Ooh, good question","Chat: waiting for the answer", "Ooh, good question!","nat",{}),
 ("DUNNO","I don't know","Chat: no answer", "Umm... I don't know!","nat",{}),
 ("BYE","Bye bye","Chat: goodbye", "Bye bye! See you soon!","nat",{}),
]
TTS_SRC = sorted({c[3] for c in CLIPS if c[3]} | {P+"mˈoʊtʃi", P+"hˈiː", P+"fwˈɑː", "Waaah!", P+"hˈɪk", P+"sˌoʊ nˈaɪs!"})
# ---------------------------------------------------------------- TTS cache (load the model once)
VOWELS = "iɪeɛæaɑɒɔoʊuʌəɚɝɜᵻAIOWYQ"
def kid_speech(p):
    p = re.sub("ɹ(?=[ˈˌ]?[" + VOWELS + "])", "w", p).replace("ɹ", "").replace("θ", "f").replace("ð", "d")
    return re.sub(r"(?<=[sk])l", "w", p)
def tts_cache(voice="af_heart", mix=None, kid=False):
    path = f"tts_{voice}.npz"
    have = dict(np.load(path)) if os.path.exists(path) else {}
    need = [t for t in TTS_SRC if t not in have]
    if need:
        from kokoro_onnx import Kokoro
        md = os.environ.get("KOKORO_DIR", os.path.join(os.path.dirname(os.path.abspath(__file__)), "models"))
        K = Kokoro(os.path.join(md, "kokoro.onnx"), os.path.join(md, "voices.bin"))
        if mix:
            vb = np.load(os.path.join(md, "voices.bin")); style = sum(vb[k] * w for k, w in mix.items()).astype(np.float32)
        for t in need:
            ph = t.startswith(P)
            if mix:
                p = t[3:] if ph else K.tokenizer.phonemize(t, "en-us")
                if t.startswith("Hmm"): p = p.replace("həm", "hˈm")
                x, sr = K.create(kid_speech(p) if kid else p, voice=style, speed=1.0, is_phonemes=True)
            else: x, sr = K.create(t[3:] if ph else t, voice=voice, speed=1.0, lang="en-us", is_phonemes=ph)
            assert sr == FS; have[t] = np.asarray(x, dtype=np.float64); print("tts", t, flush=True)
        np.savez(path, **have)
    return have
# ---------------------------------------------------------------- WORLD helpers
def analyze(x):
    x = np.ascontiguousarray(x, dtype=np.float64)
    f0, t = pw.harvest(x, FS, f0_floor=70, f0_ceil=800, frame_period=FP)
    return f0, pw.cheaptrick(x, f0, t, FS), pw.d4c(x, f0, t, FS)
def synth(f0, sp, ap):
    return pw.synthesize(np.ascontiguousarray(f0), np.ascontiguousarray(sp), np.ascontiguousarray(ap), FS, FP)
def warp(sp, alpha, log=True):          # move formants up by alpha (smaller vocal tract)
    n = sp.shape[1]; src = np.arange(n) / alpha
    s = np.log(np.maximum(sp, 1e-16)) if log else sp
    out = np.array([np.interp(src, np.arange(n), r) for r in s])
    return np.exp(out) if log else out
def retime(f0, sp, ap, factor):          # factor > 1 = longer
    n = len(f0); m = max(2, int(round(n * factor))); idx = np.linspace(0, n - 1, m)
    i0 = np.floor(idx).astype(int); i1 = np.minimum(i0 + 1, n - 1); w = (idx - i0)[:, None]
    lsp = np.log(np.maximum(sp, 1e-16)); sp2 = np.exp(lsp[i0] * (1 - w) + lsp[i1] * w)
    ap2 = ap[i0] * (1 - w) + ap[i1] * w
    v = f0 > 0; fr = np.where(v[i0] & v[i1], f0[i0] * (1 - w[:, 0]) + f0[i1] * w[:, 0], np.where(w[:, 0] < .5, f0[i0], f0[i1]))
    fr[~v[np.rint(idx).astype(int)]] = 0
    return fr, sp2, ap2
def segments(f0, min_len=4, gap=3):
    v = f0 > 0; segs = []; i = 0; n = len(f0)
    while i < n:
        if v[i]:
            j = i
            while j < n and v[j]: j += 1
            segs.append([i, j]); i = j
        else: i += 1
    merged = []
    for s in segs:
        if merged and s[0] - merged[-1][1] <= gap: merged[-1][1] = s[1]
        else: merged.append(s)
    return [s for s in merged if s[1] - s[0] >= min_len]
def smooth(a, k):
    return np.convolve(np.pad(a, k, mode="edge"), np.ones(2 * k + 1) / (2 * k + 1), "valid")
def micro(f0, a, b):                     # small natural wiggle of the original melody
    lf = np.log(np.maximum(f0[a:b], 1)); return np.exp(0.5 * (lf - smooth(lf, 8)))
def split_syllables(sg, sp, want):
    loud = np.log(sp.sum(1) + 1e-12)
    while len(sg) < want:
        k = max(range(len(sg)), key=lambda i: sg[i][1] - sg[i][0]); a, b = sg[k]
        lo, hi = a + int(.2 * (b - a)), b - int(.2 * (b - a))
        if hi - lo < 4: break
        cut = lo + int(np.argmin(smooth(loud[lo:hi], 2)))
        sg = sg[:k] + [[a, cut], [cut, b]] + sg[k + 1:]
    return sg
def apply_segs(f0, base, contours, sp=None):
    out = f0.copy(); sg = segments(f0)
    if sp is not None: sg = split_syllables(sg, sp, len(contours))
    for k, (a, b) in enumerate(sg):
        c = contours[min(k, len(contours) - 1)]; u = np.linspace(0, 1, b - a)
        st = np.interp(u, [p[0] for p in c], [p[1] for p in c])
        out[a:b] = base * 2 ** (st / 12) * micro(f0, a, b)
    out[f0 <= 0] = 0
    for a, b in segments(out, 1, 0): pass
    return out
def apply_nat(f0, base, expand, shift):
    v = f0 > 0; med = np.median(f0[v]); out = np.zeros_like(f0)
    out[v] = base * 2 ** (shift / 12) * (f0[v] / med) ** expand; return out
def add_wobble(f0, depth, rate):
    t = np.arange(len(f0)) * FP / 1000; w = 2 ** (depth * np.sin(2 * np.pi * rate * t) / 12)
    return np.where(f0 > 0, f0 * w, 0)
def nasal_env(cache):                     # the "m" sound of "Mochi": used for hums
    f0, sp, ap = analyze(cache[P + "mˈoʊtʃi"]); sg = segments(f0)[0]
    a = sg[0]; fr = range(a + 2, a + 10)
    low = [sp[i][:40].sum() / sp[i].sum() for i in fr]; best = [i for i, l in zip(fr, low) if l >= np.percentile(low, 50)]
    return np.exp(np.log(sp[best]).mean(0)), ap[best].mean(0)
def hum_frames(env, apv, contour_hz, dur, amp_curve=None):
    n = int(dur * 1000 / FP); u = np.linspace(0, 1, n)
    f0 = np.interp(u, [p[0] for p in contour_hz], [p[1] for p in contour_hz])
    a = np.ones(n) if amp_curve is None else np.interp(u, [p[0] for p in amp_curve], [p[1] for p in amp_curve])
    f = np.arange(len(env)) * FS / ((len(env) - 1) * 2); tilt = 1 / (1 + (f / 650) ** 4) + 0.002   # closed mouth: soft, muffled
    sp = np.repeat((env * tilt)[None, :], n, 0) * (a[:, None] ** 2 + 1e-6); ap = np.repeat(np.minimum(apv, 0.2)[None, :], n, 0)
    return f0, sp, ap
def noise(n, lo, hi, seed=1):
    return sosfilt(butter(2, [lo, hi], "bp", fs=FS, output="sos"), np.random.default_rng(seed).standard_normal(n))
def env_ramp(n, att, rel):
    w = np.ones(n); a = int(att * FS); r = int(rel * FS); w[:a] = np.linspace(0, 1, a); w[n - r:] = np.linspace(1, 0, r); return w

# ---------------------------------------------------------------- little robot effects
BANDS = np.geomspace(140, 8500, 23)
def robotize(y, f0, rb):
    n = len(y); nfr = len(f0)
    # carrier: a clean buzz at the snapped pitch (noise where the voice is unvoiced), made by WORLD itself
    flat = np.ones((nfr, 1025)) * 1e-3; apc = np.where(f0[:, None] > 0, 0.0, 1.0) * np.ones((nfr, 1025))
    car = synth(f0, flat, apc); car = np.pad(car, (0, max(0, n - len(car))))[:n]
    lp = butter(2, 55, "lp", fs=FS, output="sos"); out = np.zeros(n)
    for lo, hi in zip(BANDS[:-1], BANDS[1:]):            # channel vocoder: the voice's loudness per band shapes the buzz
        bp = butter(2, [lo, hi], "bp", fs=FS, output="sos")
        e = sosfilt(lp, np.abs(sosfilt(bp, y))); c = sosfilt(bp, car)
        c = c / (np.sqrt(np.mean(c ** 2)) + 1e-9); out += c * e
    out = out / (np.abs(out).max() + 1e-9) * np.abs(y).max()
    z = (1 - rb["voc"]) * y + rb["voc"] * out
    if rb["ring"]:                                       # electronic warble
        t = np.arange(n) / FS; z = z * (1 - rb["ring"] + rb["ring"] * np.sin(2 * np.pi * 72 * t))
    if rb["crush"]:                                      # tiny bit of digital grit
        h = np.repeat(z[::3], 3)[:n]; m = np.abs(h).max() + 1e-9; h = np.round(h / m * 24) / 24 * m
        z = (1 - rb["crush"]) * z + rb["crush"] * h
    return z
def beep(f, dur, amp=1.0):
    t = np.arange(int(dur * FS)) / FS; y = np.sin(2 * np.pi * f * t) + 0.25 * np.sin(2 * np.pi * 2 * f * t)
    return y * env_ramp(len(t), .004, .02) * amp
def whir(dur, f_a, f_b, amp=1.0):                        # small servo motor: buzzy hum plus gear ticks, pitch sliding
    n = int(dur * FS); u = np.linspace(0, 1, n); f = f_a + (f_b - f_a) * u; ph = np.cumsum(f) / FS
    tone = sum(np.sin(2 * np.pi * k * ph) / k for k in range(1, 9))
    tick = 0.6 + 0.4 * np.sign(np.sin(2 * np.pi * ph * 0.25))
    hiss = noise(n, 1500, 5000, 11) * 0.5
    y = (tone * 0.6 + hiss / (np.abs(hiss).max() + 1e-9)) * tick
    return y / np.abs(y).max() * env_ramp(n, .02, .05) * amp
MECH = {   # motor and beep sounds that go with some lines
  "HELLO": ("before", lambda: np.concatenate([whir(.18, 90, 220, .5), beep(880, .06, .45), np.zeros(1200), beep(1320, .08, .45)])),
  "HI": ("before", lambda: beep(1175, .05, .4)),
  "BOOP": ("before", lambda: beep(1568, .045, .4)),
  "HMM": ("before", lambda: whir(.22, 110, 200, .55)),
  "HUH": ("before", lambda: whir(.16, 140, 110, .5)),
  "OH": ("before", lambda: whir(.10, 160, 260, .5)),
  "WHOA": ("before", lambda: whir(.14, 120, 260, .5)),
  "CURIOUS": ("before", lambda: whir(.2, 110, 190, .5)),
  "AWW": ("after", lambda: whir(.32, 170, 70, .45)),
  "HUNGRY": ("after", lambda: whir(.3, 150, 70, .4)),
  "HAPPY": ("after", lambda: np.concatenate([beep(1319, .05, .35), np.zeros(700), beep(1760, .07, .35)])),
  "EXCITED": ("after", lambda: np.concatenate([beep(1568, .04, .3), np.zeros(500), beep(2093, .05, .3)])),
  "NIGHT": ("after", lambda: np.concatenate([whir(.4, 140, 50, .4), beep(523, .12, .25)])),
  "YAWN": ("after", lambda: whir(.3, 120, 60, .35)),
  "DIZZY": ("before", lambda: whir(.35, 90, 300, .45)),
  "SCAN": ("before", lambda: whir(.2, 100, 180, .5)),
  "DONE": ("after", lambda: beep(1760, .06, .35)),
}
def add_mech(cid, y, amt):
    if cid not in MECH or not amt: return y
    where, fn = MECH[cid]; m = fn(); m = m / (np.abs(m).max() + 1e-9) * np.abs(y).max() * 0.42 * amt
    a = np.abs(y); idx = np.where(a > 0.04 * a.max())[0]; y = y[max(0, idx[0] - 240): idx[-1] + 480]   # no dead air before the whir
    gap = np.zeros(int(.03 * FS))
    return np.concatenate([m, gap, y]) if where == "before" else np.concatenate([y, gap, m])

def add_glow(y, f0, amt):          # a soft pure tone that follows the voice's pitch: gives a gentle electronic sweetness
    n = len(y); tf = np.arange(len(f0)) * FP / 1000 * FS
    fs_ = np.interp(np.arange(n), tf, f0); v = fs_ > 50; ph = np.cumsum(np.where(v, fs_, 0)) / FS
    env = np.sqrt(np.convolve(y ** 2, np.ones(240) / 240, "same")); g = np.sin(2 * np.pi * ph) * env * np.where(v, 1, 0)
    g = sosfilt(butter(1, 30, "hp", fs=FS, output="sos"), g)
    return y + amt * g / (np.sqrt(np.mean(g ** 2)) + 1e-9) * np.sqrt(np.mean(y ** 2))
def baby_tone(y):                   # rounder: roll off the sharp top end that sounds shrill on a small speaker
    return sosfilt(butter(2, 4300, "lp", fs=FS, output="sos"), y)
def bloop(fa, fb, dur, amp=1.0):    # soft round "bloop" chirp
    n = int(dur * FS); u = np.linspace(0, 1, n); f = fa * (fb / fa) ** u; ph = np.cumsum(f) / FS
    return (np.sin(2 * np.pi * ph) + 0.15 * np.sin(4 * np.pi * ph)) * np.sin(np.pi * u) ** 1.2 * amp
def soft_whir(dur, fa, fb):         # quiet, muffled little motor
    w = whir(dur, fa, fb); w = sosfilt(butter(2, 1200, "lp", fs=FS, output="sos"), w); return w / (np.abs(w).max() + 1e-9)
G = lambda s: np.zeros(int(s * FS))
SOFTMECH = {
  "HELLO": ("before", lambda: np.concatenate([bloop(420, 760, .12), G(.04), bloop(620, 980, .11)])),
  "HI": ("before", lambda: bloop(650, 900, .07)),
  "HMM": ("before", lambda: soft_whir(.18, 90, 150)),
  "HUH": ("before", lambda: soft_whir(.14, 140, 100)),
  "OH": ("before", lambda: bloop(480, 820, .06)),
  "WHOA": ("before", lambda: soft_whir(.14, 100, 200)),
  "AWW": ("after", lambda: bloop(640, 330, .26)),
  "HUNGRY": ("after", lambda: bloop(520, 300, .22)),
  "HAPPY": ("after", lambda: np.concatenate([bloop(700, 1000, .06), G(.03), bloop(880, 1250, .07)])),
  "EXCITED": ("after", lambda: np.concatenate([bloop(600, 850, .05), G(.02), bloop(750, 1050, .05), G(.02), bloop(900, 1300, .06)])),
  "NIGHT": ("after", lambda: bloop(560, 220, .38)),
  "DONE": ("after", lambda: bloop(800, 1150, .07)),
  "IWIN": ("after", lambda: np.concatenate([bloop(700, 1000, .06), G(.03), bloop(880, 1250, .07)])),
  "SPARKLY": ("after", lambda: np.concatenate([bloop(1000, 1300, .04), G(.02), bloop(1200, 1550, .05)])),
}
def add_softmech(cid, y, amt):
    if cid not in SOFTMECH or not amt: return y
    where, fn = SOFTMECH[cid]; m = fn(); m = m / (np.abs(m).max() + 1e-9) * np.abs(y).max() * amt
    a = np.abs(y); idx = np.where(a > 0.04 * a.max())[0]; y = y[max(0, idx[0] - 240): idx[-1] + 480]
    gap = G(.035); return np.concatenate([m, gap, y]) if where == "before" else np.concatenate([y, gap, m])
# ---------------------------------------------------------------- build one line
def render(V, cid, src, mode, o, cache, env):
    base = V["median"]; alpha = V["alpha"]
    def finish_world(f0, sp, ap, tempo=None):
        f0, sp, ap = retime(f0, sp, ap, 1 / (tempo or V["tempo"]))
        if V["robot"]:                       # robot cutie: pitch snaps toward musical notes, steadier
            v = f0 > 0; st = 12 * np.log2(np.maximum(f0, 1) / 440); q = np.round(st)
            f0 = np.where(v, 440 * 2 ** ((0.3 * st + 0.7 * q) / 12), 0)
        if "baby" in V:
            bb = V["baby"]; v = f0 > 0
            f0 = np.where(v, base * (np.maximum(f0, 1) / base) ** bb["cs"], 0)                 # how big the pitch swings are
            if bb.get("sm", 5): f0 = np.where(v, np.exp(smooth(np.log(np.maximum(f0, 1)), bb.get("sm", 5))), 0)
            if "cap" in bb:                                                                     # tame only the squeaky top notes
                c = bb["cap"]; f0 = np.where(f0 > c, c * (f0 / c) ** 0.45, f0)
            y = synth(f0, warp(sp, alpha), warp(ap, alpha, log=False) * bb.get("apk", 0.6))
            return add_glow(y, f0, bb["glow"])
        if "rb" in V:
            rb = V["rb"]; v = f0 > 0; st = 12 * np.log2(np.maximum(f0, 1) / 440)
            q = np.round(st); f0 = np.where(v, 440 * 2 ** (((1 - rb["quant"]) * st + rb["quant"] * q) / 12), 0)
            f0 = np.where(v, np.exp(smooth(np.log(np.maximum(f0, 1)), 3)), 0)          # quick glides between notes
            y = synth(f0, warp(sp, alpha), warp(ap, alpha, log=False))
            return robotize(y, f0, rb)
        return synth(f0, warp(sp, alpha), warp(ap, alpha, log=False))
    if mode in ("nat", "segs"):
        f0, sp, ap = analyze(cache[src])
        if "stretch" in o:                   # stretch the voiced middle so a vowel can carry a melody
            sg = segments(f0); a, b = sg[0][0], sg[-1][1]
            parts = [retime(f0[:a], sp[:a], ap[:a], 1) if a else None, retime(f0[a:b], sp[a:b], ap[a:b], o["stretch"]), retime(f0[b:], sp[b:], ap[b:], 1) if b < len(f0) else None]
            parts = [p for p in parts if p is not None and len(p[0])]
            f0 = np.concatenate([p[0] for p in parts]); sp = np.concatenate([p[1] for p in parts]); ap = np.concatenate([p[2] for p in parts])
        if mode == "nat": f0 = apply_nat(f0, base, o.get("expand", V["expand"]), o.get("shift", 0))
        else: f0 = apply_segs(f0, base, o["c"], sp)
        if "wobble" in o: f0 = add_wobble(f0, *o["wobble"])
        if "breathy" in o: ap = np.minimum(1, ap + o["breathy"] * (1 - ap))
        return finish_world(f0, sp, ap, (o.get("tempo", 1) * V["tempo"]))
    nenv, nap = env
    if mode == "fxbub":                  # shower hiss with little bubble pops
        n = int(1.4 * FS); y = noise(n, 1800, 6000, 21) * 0.10 * env_ramp(n, .15, .3); r = np.random.default_rng(5); t0 = 0.05
        while t0 < 1.25:
            f = r.uniform(500, 1100); d = r.uniform(.035, .07); m = int(d * FS); u = np.linspace(0, 1, m)
            ph = np.cumsum(f * (1 + 1.4 * u)) / FS; b = np.sin(2 * np.pi * ph) * np.exp(-u * 5)
            a = int(t0 * FS); y[a:a + m] += b[:len(y[a:a + m])] * r.uniform(.5, 1); t0 += r.uniform(.07, .2)
        return y
    if mode == "fxshake":                # brrrr: fluttering air with tiny water plinks
        n = int(0.5 * FS); t = np.arange(n) / FS
        y = noise(n, 400, 3000, 31) * (0.5 + 0.5 * np.sign(np.sin(2 * np.pi * 19 * t))) * env_ramp(n, .03, .12) * 0.5
        r = np.random.default_rng(9)
        for k in range(6):
            a = int(r.uniform(.02, .42) * FS); m = int(.03 * FS); u = np.linspace(0, 1, m); f = r.uniform(1400, 2400)
            y[a:a + m] += np.sin(2 * np.pi * f * u * .03 * (1 + u)) * np.exp(-u * 6) * .6
        return y
    if mode == "fxcrunch":               # tiny crunchy bite
        n = int(0.14 * FS); y = np.zeros(n); r = np.random.default_rng(13)
        for k in range(7):
            a = int(r.uniform(0, .08) * FS); m = int(r.uniform(.008, .02) * FS)
            g = noise(m, 1200, 5500, 40 + k) * np.exp(-np.linspace(0, 5, m)); y[a:a + m] += g / (np.abs(g).max() + 1e-9) * r.uniform(.4, 1)
        return y * np.exp(-np.linspace(0, 2.5, n))
    if mode == "fxboing":                # food lands: a soft springy boing
        n = int(0.42 * FS); u = np.linspace(0, 1, n); tt = u * 0.42
        f = np.where(tt < .1, 900 - 5500 * tt, 350 + 90 * np.sin(2 * np.pi * 9 * tt) * np.exp(-tt * 7))
        ph = np.cumsum(f) / FS; return (np.sin(2 * np.pi * ph) + .2 * np.sin(4 * np.pi * ph)) * env_ramp(n, .005, .12)
    if mode == "hum":                    # happy closed-mouth "mmm~" with a purr flutter
        f0, sp, ap = hum_frames(nenv, nap, [(0, base * .85), (.3, base * 1.12), (.7, base), (1, base * .82)], 0.95, [(0, 0), (.12, 1), (.8, .9), (1, 0)])
        y = finish_world(f0, sp, ap, 1.0); t = np.arange(len(y)) / FS
        return y * (0.72 + 0.28 * np.sin(2 * np.pi * 22 * t))
    if mode == "hmm":                    # curious "hm?" with a question lift
        f0, sp, ap = hum_frames(nenv, nap, [(0, base * .95), (.45, base * .95), (1, base * 1.5)], 0.42, [(0, 0), (.15, 1), (.85, 1), (1, 0)])
        return finish_world(f0, sp, ap, 1.0)
    if mode == "hmph":                   # pouty "hm!" then a little puff of air
        f0, sp, ap = hum_frames(nenv, nap, [(0, base * 1.05), (1, base * .78)], 0.2, [(0, 0), (.2, 1), (.8, 1), (1, 0)])
        y = finish_world(f0, sp, ap, 1.0); n = int(0.16 * FS)
        puff = noise(n, 500, 2500) * np.exp(-np.linspace(0, 5, n)); puff = puff / np.abs(puff).max() * np.abs(y).max() * 0.55
        return np.concatenate([y, puff])
    if mode == "nice":                   # "mmm~ so nice!"
        f0, sp, ap = hum_frames(nenv, nap, [(0, base * .9), (.5, base * 1.15), (1, base * .95)], 0.45, [(0, 0), (.15, 1), (.85, 1), (1, .3)])
        y1 = finish_world(f0, sp, ap, 1.0)
        g = analyze(cache[P + "sˌoʊ nˈaɪs!"]); y2 = finish_world(apply_nat(g[0], base, 1.6, 1), g[1], g[2])
        return np.concatenate([y1, np.zeros(int(.08 * FS)), y2 / np.abs(y2).max() * np.abs(y1).max()])
    if mode == "giggle":                 # anime-style "hi-hi-hi-hiii"
        f0, sp, ap = analyze(cache[P + "hˈiː"]); sg = segments(f0)[0]; a = max(0, sg[0] - 6)
        out = []
        for i, (st, d, gapms) in enumerate([(8, .09, 60), (7, .085, 50), (5.5, .085, 45), (4, .085, 45), (9, .2, 0)]):
            ff, ss, aa = f0[a:sg[1]].copy(), sp[a:sg[1]], ap[a:sg[1]]
            k = (d * 1000 / FP) / len(ff); ff, ss, aa = retime(ff, ss, aa, k)
            v = ff > 0; u = np.linspace(0, 1, len(ff))
            ff[v] = base * 2 ** ((st + (np.interp(u, [0, .4, 1], [0, 2, -3]) if i == 4 else 0)) / 12)[v] if i == 4 else base * 2 ** (st / 12)
            y = finish_world(ff, ss, aa, 1.0); y = y * env_ramp(len(y), .008, .03) * (1 - .06 * i)
            out += [y, np.zeros(int(gapms / 1000 * FS))]
        return np.concatenate(out)
    if mode == "yawn":                   # little breath in, "fwaaaah" up and down, closing to "mm"
        f0, sp, ap = analyze(cache[P + "fwˈɑː"]); sg = segments(f0); a, b = sg[0][0], sg[-1][1]
        L = b - a; s0, s1 = a + int(.3 * L), b - int(.2 * L)
        head = (f0[:s0], sp[:s0], ap[:s0])
        vf, vs, va = retime(f0[s0:s1], sp[s0:s1], ap[s0:s1], (0.95 * 1000 / FP) / (s1 - s0))
        n = len(vf); u = np.linspace(0, 1, n)
        vf = base * 2 ** (np.interp(u, [0, .22, .45, 1], [1, 6, 4.5, -3]) / 12)
        hf, hs, ha = hum_frames(nenv, nap, [(0, base * 2 ** (-2 / 12)), (1, base * 2 ** (-5 / 12))], 0.32, [(0, .9), (.6, .7), (1, 0)])
        k = 16; lv = np.log(vs[-1]); lh = np.log(hs[0] + 1e-16)   # glide from "aah" to "mm"
        for i in range(k): vs[n - k + i] = np.exp(lv * (1 - i / k) + lh * (i / k))
        hf0 = np.zeros(len(head[0])); hv = head[0] > 0; hf0[hv] = base * 2 ** (2 / 12)
        f0c = np.concatenate([hf0, vf, hf]); spc = np.concatenate([head[1], vs, hs]); apc = np.concatenate([head[2], np.minimum(1, va + .15), ha])
        amp = np.ones(len(f0c)); m0 = len(hf0); amp[m0:m0 + n] = np.interp(u, [0, .15, .8, 1], [.6, 1, .9, .8])
        y = finish_world(f0c, spc * (amp[:, None] ** 2), apc, 1.0)
        ni = int(.26 * FS); inh = noise(ni, 700, 3800, 7) * np.sin(np.linspace(0, np.pi, ni)) ** 1.5
        inh = inh / np.abs(inh).max() * np.abs(y).max() * .18
        return np.concatenate([inh, np.zeros(int(.05 * FS)), y])
    if mode == "cry":                    # cartoon "waaah" with a wobble, then two little sniffles
        f0, sp, ap = analyze(cache["Waaah!"]); sg = segments(f0); a, b = sg[0][0], sg[-1][1]
        mf, ms, ma = retime(f0[a:b], sp[a:b], ap[a:b], 1.7); u = np.linspace(0, 1, len(mf))
        mf = base * 2 ** ((np.interp(u, [0, .2, .7, 1], [5, 9, 7, 0]) + 0.45 * np.sin(2 * np.pi * 6.5 * u * len(u) * FP / 1000)) / 12)
        f0c = np.concatenate([f0[:a] * 0, mf]); spc = np.concatenate([sp[:a], ms]); apc = np.concatenate([ap[:a], ma])
        y = finish_world(np.where(np.concatenate([f0[:a], mf]) > 0, f0c, 0) if a else mf, spc if a else ms, apc if a else ma, 1.0)
        g = analyze(cache[P + "hˈɪk"]); hs = []
        for st in (9, 7):
            sg2 = segments(g[0]); a2, b2 = max(0, sg2[0][0] - 3), min(len(g[0]), sg2[-1][1] + 3)
            ff = np.where(g[0][a2:b2] > 0, base * 2 ** (st / 12), 0); yy = finish_world(ff, g[1][a2:b2], g[2][a2:b2], 1.4)
            yy = yy * env_ramp(len(yy), .005, .02)
            hs += [np.zeros(int(.09 * FS)), yy / np.abs(yy).max() * np.abs(y).max() * .6]
        return np.concatenate([y] + hs)
    raise ValueError(mode)
# ---------------------------------------------------------------- speaker finish + files
HP = butter(2, 170, "hp", fs=16000, output="sos")
def ulaw_enc(x):
    x = np.clip(x, -1, 1); y = np.sign(x) * np.log1p(255 * np.abs(x)) / np.log1p(255); return np.round((y + 1) / 2 * 255).astype(np.uint8)
def ulaw_dec(b):
    y = b.astype(np.float64) / 255 * 2 - 1; return np.sign(y) * (256 ** np.abs(y) - 1) / 255
def finish(y):
    y = resample_poly(y, 2, 3); y = sosfilt(HP, y)
    a = np.abs(y); idx = np.where(a > 0.02 * a.max())[0]; y = y[max(0, idx[0] - 400): idx[-1] + 480]
    y = y / (np.abs(y).max() + 1e-9) * 0.93
    f = 96; w = np.ones(len(y)); w[:f] = np.linspace(0, 1, f); w[-f:] = np.linspace(1, 0, f); return y * w
if __name__ == "__main__":
    vname = sys.argv[1] if len(sys.argv) > 1 else "cute"; out = sys.argv[2] if len(sys.argv) > 2 else "v2_" + vname
    only = sys.argv[3].split(",") if len(sys.argv) > 3 else None
    V = VOICES[vname]; cache = tts_cache(vname, V["mix"], V["kid"]) if "mix" in V else tts_cache(); env = nasal_env(cache); os.makedirs(out, exist_ok=True); meta = []
    for cid, label, desc, src, mode, o in CLIPS:
        if only and cid not in only: continue
        y = render(V, cid, src, mode, o, cache, env)
        if "rb" in V: y = add_mech(cid, y, V["rb"]["mech"])
        if "baby" in V: y = add_softmech(cid, baby_tone(y), V["baby"]["mech"])
        y = finish(y)
        if V["robot"]: y = y + 0.42 * np.concatenate([np.zeros(48), y[:-48]]); y = y / np.abs(y).max() * 0.93   # little metal shimmer
        b = ulaw_enc(y); open(f"{out}/{cid}.ulaw", "wb").write(b.tobytes()); sf.write(f"{out}/{cid}.wav", ulaw_dec(b), 16000, subtype="PCM_16")
        meta.append(dict(id=cid, label=label, desc=desc, n=len(b))); print(f"{cid:10s} {len(b)/16000:.2f}s", flush=True)
    if not only: json.dump(meta, open(f"{out}/meta.json", "w"), indent=0)
