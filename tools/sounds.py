"""Builds assets/sounds: every recorded and drum-machine sound the plugins carry.

    python tools/sounds.py            everything
    python tools/sounds.py finger     only these

Needs numpy, scipy and soundfile. Recordings come from open libraries at fixed versions (see
assets/sounds/CREDITS.md) and are kept in build/src. Each result is one Ogg file with all its takes
in a row, and a text file saying where each one starts:

    start length note layer take gain loopStart loopEnd [key]

key is the note it is played for. Without one that is worked out from note, its true pitch.

Layer 0 is the quietest. For drums, note is the General MIDI drum. Gains are applied on playback.
"""
import concurrent.futures as cf, io, os, sys, urllib.parse, urllib.request, zipfile
import numpy as np, soundfile as sf
from scipy.signal import butter, sosfilt, resample_poly, fftconvolve

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
CACHE, OUT, SR = os.path.join(ROOT, 'build', 'src', 'files'), os.path.join(ROOT, 'assets', 'sounds'), 44100
LIBS = {
    'meat': ('sfzinstruments/karoryfer.meatbass', 'ac9e859564bda286ab5ec672d00ff1aa2fef2895'),
    'rusty': ('sfzinstruments/karoryfer.big-rusty-drums', 'f07ce00df34a46b6b08375be56fe116cf15782bc'),
    'swirly': ('sfzinstruments/karoryfer.swirly-drums', 'c40dafe0011cb2e54c0c220ff0fa308a11fc60f5'),
    'virtuosity': ('sfzinstruments/virtuosity_drums', '9f04cf9a734527edfbb0a4eee1f674e45bbf71bc'),
    'gm': ('sfzinstruments/Discord-SFZ-GM-Bank', '7a9c478fe331f94f246d33332f0adedb25bbbe27'),
    'vcsl': ('sgossner/VCSL', '7f9e4b50cf48d03092cbcb8091c77bc67cd81409'),
    'vsco': ('sgossner/VSCO-2-CE', '52ceb8232052f43e60090dbdccc6eff7d0252ac2'),
    'rhodes': ('sfzinstruments/jlearman.jRhodes3d', '4508215a0ec6613a2af19d6f4dc7b329e0e7bba0'),
}
KICK, STICK, SNARE, CLAP, FLOOR, CLOSED, PEDAL, LOW, OPEN, MID, CRASH, HIGH, RIDE, TAMB, BELL, SHAKER = 36, 37, 38, 39, 41, 42, 44, 45, 46, 47, 49, 50, 51, 54, 56, 70
rng = np.random.default_rng(7)

def local(lib, path): return os.path.join(CACHE, lib, path.replace('/', '__'))

def fetch(items):
    def one(item):
        lib, path = item
        f = local(lib, path)
        if os.path.exists(f): return
        repo, commit = LIBS[lib]
        for attempt in range(4):
            try:
                data = urllib.request.urlopen('https://raw.githubusercontent.com/%s/%s/%s' % (repo, commit, urllib.parse.quote(path)), timeout=60).read()
                break
            except Exception as e:
                if attempt == 3 or getattr(e, 'code', 0) == 404: raise RuntimeError('%s: %s' % (path, e))
        os.makedirs(os.path.dirname(f), exist_ok=True)
        with open(f + '.part', 'wb') as h: h.write(data)
        os.replace(f + '.part', f)
    with cf.ThreadPoolExecutor(12) as pool: list(pool.map(one, set(items)))

def load(lib, path, seconds=None):
    x, sr = sf.read(local(lib, path), always_2d=True, dtype='float64')
    if seconds: x = x[:int(seconds * sr)]
    if sr != SR:
        g = np.gcd(sr, SR); x = resample_poly(x, SR // g, sr // g, axis=0)
    return x[:, :2]

def stereo(x): return np.repeat(x, 2, axis=1) if x.shape[1] == 1 else x
def mono(x): return x.mean(axis=1, keepdims=True)
def db(v): return 10 ** (v / 20)
def filt(x, kind, hz, order=2): return sosfilt(butter(order, hz, kind, fs=SR, output='sos'), x, axis=0)
def bell(x, hz, gain, q=1.0):
    A, w = 10 ** (gain / 40), 2 * np.pi * hz / SR; a = np.sin(w) / (2 * q); c = np.cos(w)
    sos = np.array([[1 + a * A, -2 * c, 1 - a * A, 1 + a / A, -2 * c, 1 - a / A]]) / (1 + a / A)
    return sosfilt(sos, x, axis=0)
def drive(x, amount):
    up = resample_poly(x, 4, 1, axis=0)
    return resample_poly(np.tanh(up * amount) / np.tanh(amount), 1, 4, axis=0)
def squash(x, amount, release=0.12, attack=0.004):
    """A compressor: amount 0 to 1 evens the envelope out."""
    env = np.abs(x).max(axis=1); up, down = 1 - np.exp(-1 / (attack * SR)), 1 - np.exp(-1 / (release * SR)); e = 0.0; out = np.empty(len(env))
    for i, v in enumerate(env): e += (up if v > e else down) * (v - e); out[i] = e
    top = out.max() + 1e-9
    return x * (((out + 0.02 * top) / top) ** -amount)[:, None]

def trim(x, threshold=-42, before=0.0012, skip=0.0):
    env = np.abs(x).max(axis=1); i = int(np.argmax(env[int(skip * SR):] > env.max() * db(threshold))) + int(skip * SR)
    i = max(0, i - int(before * SR)); x = x[i:].copy(); n = min(len(x), int(before * SR)) or 1
    x[:n] *= np.linspace(0, 1, n)[:, None]
    return x
def fade(x, seconds, tail=0.3):
    """Cut to length with the last part faded away."""
    n = min(len(x), int(seconds * SR)); x = x[:n].copy(); t = max(1, int(min(tail, seconds * 0.6) * SR)); t = min(t, n)
    x[-t:] *= (np.cos(np.linspace(0, np.pi, t)) * 0.5 + 0.5)[:, None]
    return x
def shorten(x, ring, hold=0.03):
    t = np.arange(len(x)) / SR
    return x * np.exp(-np.maximum(0, t - hold) / ring)[:, None]
def pitched(x, semis):
    r = 2 ** (semis / 12); pos = np.arange(0, len(x) - 1, r)
    return np.stack([np.interp(pos, np.arange(len(x)), x[:, c]) for c in range(x.shape[1])], axis=1)

def pitch_of(x, guess):
    """Frequency in hertz close to a guess, by averaged autocorrelation with the octave checked."""
    m = mono(x)[:, 0]; hz = 440 * 2 ** ((guess - 69) / 12); a = int(0.12 * SR); seg = m[a:a + int(max(0.5, 12 / hz) * SR)]
    if len(seg) < 4 * SR / hz: return hz
    seg = seg - seg.mean(); n = len(seg); f = np.fft.rfft(seg * np.hanning(n), 4 * n); ac = np.fft.irfft(np.abs(f) ** 2)[:n]
    w = np.fft.irfft(np.abs(np.fft.rfft(np.hanning(n), 4 * n)) ** 2)[:n]; ac = ac / np.maximum(w, w[0] * 0.05)
    lo, hi = int(SR / hz / 1.09), int(SR / hz * 1.09) + 2; k = lo + int(np.argmax(ac[lo:hi]))
    if k <= lo or k >= hi - 1: return hz
    # Several periods later the same peak says more precisely how long one is.
    many = max(1, min(8, int(0.25 * SR / k))); c = many * k; r = max(2, k // 12); j = c - r + int(np.argmax(ac[c - r:c + r + 1]))
    if 0 < j < n - 1: d = ac[j - 1] - 2 * ac[j] + ac[j + 1]; j = j + (float(np.clip(0.5 * (ac[j - 1] - ac[j + 1]) / d, -1, 1)) if d else 0)
    return SR * many / j

def looped(x, start, end, cross):
    """Makes x[start:end] repeat without a seam. Returns the audio up to end, and the loop."""
    s, e, c = int(start * SR), int(end * SR), int(cross * SR); m = mono(x)[:, 0]
    # Move the end to where the waves line up best with the start.
    ref = m[s - c:s]; best, at = -1, e
    for k in range(e - int(0.03 * SR), min(len(m), e + int(0.03 * SR)), 2):
        seg = m[k - c:k]; v = np.dot(ref, seg) / (np.linalg.norm(ref) * np.linalg.norm(seg) + 1e-9)
        if v > best: best, at = v, k
    y = x[:at].copy(); t = np.linspace(0, 1, c)[:, None]
    p = 0.5 if best < 0.5 else 1.0   # unlike sounds need their power kept, like ones their level
    y[at - c:at] = y[at - c:at] * (1 - t) ** p + x[s - c:s] * t ** p
    return np.concatenate([y, y[s:s + 64]]), s, at

class Pack:
    def __init__(self, name, channels, quality): self.name, self.ch, self.q, self.parts, self.rows, self.at = name, channels, quality, [], [], 0
    def add(self, x, note, layer, take, gain=1.0, loop=(0, 0)):
        x = stereo(x) if self.ch == 2 else mono(x); top = np.abs(x).max() + 1e-9; x = x / top * 0.89; gain *= top / 0.89
        self.rows.append('%d %d %.3f %d %d %.4f %d %d' % (self.at, len(x), note, layer, take, gain, loop[0], loop[1]))
        gap = np.zeros((int(0.02 * SR), self.ch)); self.parts += [x, gap]; self.at += len(x) + len(gap)
    def save(self):
        os.makedirs(OUT, exist_ok=True); x = np.concatenate(self.parts).astype('float32'); path = os.path.join(OUT, self.name + '.ogg')
        with sf.SoundFile(path, 'w', SR, self.ch, format='OGG', subtype='VORBIS', compression_level=1 - self.q) as f:
            for i in range(0, len(x), 65536): f.write(x[i:i + 65536])   # libsndfile falls over on one huge write
        with open(os.path.join(OUT, self.name + '.txt'), 'w', newline='\n') as f: f.write('\n'.join(self.rows) + '\n')
        got = sf.info(path).frames
        assert abs(got - len(x)) < 2, (self.name, got, len(x))
        print('%-9s %3d takes %6.1f s %6.0f kB' % (self.name, len(self.rows), len(x) / SR, os.path.getsize(path) / 1024), flush=True)

NAMES = {'c': 0, 'd': 2, 'e': 4, 'f': 5, 'g': 7, 'a': 9, 'b': 11}
def midi(name, shift=0):
    n = name.lower(); v = NAMES[n[0]]; rest = n[1:]
    if rest[0] == '#': v += 1; rest = rest[1:]
    elif rest[0] == 'b': v -= 1; rest = rest[1:]
    return v + 12 * (int(rest) + 1) + shift

#==============================================================================
def grounded(x, hz, want=-6, most=8, least=0):
    """Lifts the fundamental to the same share of every note. Pickups catch some notes' far better than others'."""
    m = x[:SR // 2, 0]; power = np.abs(np.fft.rfft(m * np.hanning(len(m)))) ** 2; f = np.fft.rfftfreq(len(m), 1 / SR)
    share = 10 * np.log10(power[(f > hz * .8) & (f < hz * 1.2)].sum() / power.sum() + 1e-9)
    return bell(x, hz, float(np.clip(want - share, -least, most)), 1.8)

def jazz_bass(name, style, shape=None, seconds=5.5):
    """Every fret of a Jazz Bass through a studio preamp and a miked amp."""
    zipped = os.path.join(ROOT, 'build', 'src', 'meta', 'wav.zip')
    if not os.path.exists(zipped): os.makedirs(os.path.dirname(zipped), exist_ok=True); urllib.request.urlretrieve(JAZZ, zipped + '.part'); os.replace(zipped + '.part', zipped)
    z = zipfile.ZipFile(zipped); files = {os.path.basename(n): n for n in z.namelist()}
    p = Pack(name, 1, .5); lone = []; names = 'C Cs D Ds E F Fs G Gs A As B'.split(); open_strings = {'E': 28, 'A': 33, 'D': 38, 'G': 43}; at = {}; report = []
    def play(string, n):
        f = files['INSBassElectric_String%s_%s_%s%d_01.wav' % (string, style, names[n % 12], n // 12 - 1)]; x, sr = sf.read(io.BytesIO(z.read(f)), always_2d=True); x = mono(x)
        g = np.gcd(sr, SR); x = resample_poly(x, SR // g, sr // g, axis=0); x = fade(trim(filt(x, 'highpass', 20), -40), seconds, 2.0)
        note = 69 + 12 * np.log2(pitch_of(x, n) / 440); note = note if abs(note - n) < .35 else n; x = grounded(x, 440 * 2 ** ((note - 69) / 12)); x = shape(x) if shape else x; report.append((note - n) * 100)
        loud = np.sqrt((x[int(.02 * SR):int(.35 * SR)] ** 2).mean()); return x, note, 0.20 / loud
    for n in range(28, 56):
        # The lowest string within easy reach first, then the same note on the next string down as a second take.
        reach = [s for s, o in open_strings.items() if o <= n <= o + 12]; first = [s for s in reach if n - open_strings[s] <= 4] or reach[-1:]; first = first[-1]; others = [s for s in reach if s != first]
        for take, s in enumerate([first] + others[-1:]): x, note, g = play(s, n); p.add(x, note, 0, take, g); p.rows[-1] += ' %d' % n; at.setdefault(n, p.rows[-1])
        if not others: lone.append(n)
    # Low notes exist on one string only. There the next fret up, a semitone slower, stands in as the second take.
    for n in lone:
        r = at[n + 1 if n < 55 else n - 1].split(); r[4], r[8] = '1', str(n); p.rows.append(' '.join(r))
    print('    tuning corrected by %.0f to %.0f cents' % (min(report), max(report))); p.save()

BANDS = ((400, .9), (900, .9), (1900, .9))
def upright_bass():
    """One double bass, with the jumps in tone and attack between neighbouring notes evened out."""
    notes, layers = 'c1 eb1 gb1 a1 c2 eb2 gb2 a2 c3 eb3'.split(), ['vl1', 'vl2', 'vl3', 'vl4']; path = lambda n, l, r: 'Samples/pizz/%s_%s_rr%d.wav' % (n, l, r)
    fetch([('meat', path(n, l, r)) for n in notes for l in layers for r in (1, 2, 3)]); p = Pack('upright', 1, .45); report = []
    # A small wooden room, quiet and without any lows.
    m = int(.22 * SR); room = np.random.default_rng(3).standard_normal((m, 1)) * np.exp(-np.arange(m) / (.045 * SR))[:, None]; room[:int(.006 * SR)] = 0
    room = filt(filt(room, 'highpass', 220), 'lowpass', 3800); room /= np.sqrt((room ** 2).sum())
    def shares(x):
        m = x[:SR // 2, 0]; power = np.abs(np.fft.rfft(m * np.hanning(len(m)))) ** 2; f = np.fft.rfftfreq(len(m), 1 / SR)
        return np.array([10 * np.log10(power[(f > hz * .67) & (f < hz * 1.5)].sum() / power.sum() + 1e-9) for hz, q in BANDS])
    for li, l in enumerate(layers):
        takes = []
        for n in notes:
            for r in (1, 2, 3):
                x = fade(trim(filt(mono(load('meat', path(n, l, r), 5.5)), 'highpass', 26), -34), 4.6, 1.4)
                g = midi(n); note = 69 + 12 * np.log2(pitch_of(x, g) / 440); note = note if abs(note - g) < .35 else g; report.append((note - g) * 100)
                x = grounded(x, 440 * 2 ** ((note - 69) / 12), -4, 7, 4); takes.append((x, note, r - 1, shares(x)))
        usual = np.median([t[3] for t in takes], axis=0)
        for x, note, r, had in takes:
            for (hz, q), gain in zip(BANDS, np.clip(.65 * (usual - had), -6, 6)): x = bell(x, hz, float(gain), q)
            x = bell(x, 1500, 3, .6); loud = np.sqrt((x[int(.03 * SR):int(.35 * SR)] ** 2).mean())
            # Plucks that stick out a long way are rounded off; the rest are untouched.
            top = loud * db(13); over = np.abs(x) > .7 * top; x = np.where(over, np.sign(x) * top * (.7 + .3 * np.tanh((np.abs(x) / top - .7) / .3)), x)
            x = x + .13 * fftconvolve(x, room, axes=0)[:len(x)]; p.add(fade(x, 4.6, 1.0), note, li, r, 0.20 / loud)
    print('    tuning corrected by %.0f to %.0f cents' % (min(report), max(report))); p.save()

BASS = {
    'finger': lambda: jazz_bass('finger', 'Finger', lambda x: bell(bell(x, 1000, 3.5, .7), 2800, 5, .7)),
    'pick': lambda: jazz_bass('pick', 'Pick'),
    'mellow': lambda: jazz_bass('mellow', 'Vintage'),
    'upright': upright_bass,
}

#==============================================================================
def spread(top, count):
    """Which recorded layers to keep, softest to hardest."""
    return [max(1, int(round(v))) for v in np.linspace(max(1, top * 0.22), top, count)]

LEVELS = {KICK: .95, SNARE: .82, STICK: .50, CLAP: .62, CLOSED: .30, PEDAL: .24, OPEN: .34, RIDE: .30, CRASH: .50, HIGH: .66, MID: .68, LOW: .70, FLOOR: .74, BELL: .34, SHAKER: .22, TAMB: .30}

def kit(name, pieces, quality=0.5, finish=None):
    """pieces: note, layers, takes, seconds, mics as (gain, lib, pattern), then a function that shapes the sound."""
    want = []
    for note, layers, takes, seconds, mics, shape in pieces:
        for l in layers:
            for t in takes: want += [(lib, pat.format(v=l, r=t)) for g, lib, pat in mics]
    fetch(want); p = Pack(name, 2, quality)
    for note, layers, takes, seconds, mics, shape in pieces:
        for li, l in enumerate(layers):
            hits = []
            for t in takes:
                xs = [g * stereo(load(lib, pat.format(v=l, r=t), seconds + 0.6)) for g, lib, pat in mics]; n = max(map(len, xs))
                x = sum(np.pad(a, ((0, n - len(a)), (0, 0))) for a in xs)
                x = fade(trim(x, -30 if note in (KICK, SNARE) else -34), seconds, seconds * 0.5)
                if shape: x = shape(x)
                if finish: x = finish(x, note)
                hits.append(x)
            top = np.mean([np.abs(h).max() for h in hits])
            for t, h in enumerate(hits): p.add(h, note, li, t, LEVELS[note] / top)
    p.save()

def chain(*fs):
    def run(x):
        for f in fs: x = f(x)
        return x
    return run
def eq(hz, gain, q=1.0): return lambda x: bell(x, hz, gain, q)
def hp(hz): return lambda x: filt(x, 'highpass', hz)
def lp(hz): return lambda x: filt(x, 'lowpass', hz)
def short(ring, hold=.03): return lambda x: shorten(x, ring, hold)
def sat(a): return lambda x: drive(x / (np.abs(x).max() + 1e-9), a)
def comp(a, release=.12): return lambda x: squash(x, a, release)
def pan(p): return lambda x: x * np.array([np.cos((p + 1) * np.pi / 4), np.sin((p + 1) * np.pi / 4)]) * 1.414
def tune(s): return lambda x: pitched(x, s)

V, R, S = 'virtuosity', 'rusty', 'swirly'
def extras(tamb=True):
    c = [(1, 'vcsl', 'Idiophones/Struck Idiophones/Claps/Clap_rr{r}.wav')]
    return [(CLAP, [1], [1, 2, 3], .5, c, chain(hp(350), eq(1400, 4), sat(1.2), short(.12))),
            (SHAKER, [1], [1, 2, 3, 4], .25, [(1, V, 'Samples/perc/mid/shaker/LShaker_Shake1D_rr{r}_Mid.wav')], chain(hp(1800), pan(.35))),
            (TAMB, [1], [1, 2, 3], .5, [(1, V, 'Samples/perc/mid/tambourine/Tamb1_Shake_rr{r}_Mid.wav')], chain(hp(900), pan(-.3))),
            (BELL, [1], [1, 2], .5, [(1, V, 'Samples/perc/mid/cowbell/Cowbell1_Normal_v1_rr{r}_Mid.wav')], pan(.25))]

def rusty(close, over, kick='kick_24', snare='center', snaretop=10, shapes={}):
    def s(n, *more): return chain(*more, *([shapes[n]] if n in shapes else []))
    def two(folder, stem, c=close, o=over): return [(c, R, 'Samples/%s/cl/%s_vl{v}_rr{r}.flac' % (folder, stem)), (o, R, 'Samples/%s/oh/%s_vl{v}_rr{r}.flac' % (folder, stem))]
    code = {'center': 'sn_center', 'rimshot': 'sn_rims'}[snare]
    hats = [2, 4, 6, 8]
    pieces = [
        (KICK, spread(14 if kick == 'kick_24' else 6, 4), [1, 2, 3], .8, [(1, R, 'Samples/%s/kick/kick/%s_vl{v}_rr{r}.flac' % (kick, 'k' if kick == 'kick_24' else 'k_nodamp')), (over * .8, R, 'Samples/%s/kick/oh/%s_vl{v}_rr{r}.flac' % (kick, 'k' if kick == 'kick_24' else 'k_nodamp'))], s(KICK)),
        (SNARE, spread(snaretop, 5), [1, 2, 3], .9, [(close, R, 'Samples/snare_14/%s/top/%s_vl{v}_rr{r}.flac' % (snare, code)), (close * .5, R, 'Samples/snare_14/%s/btm/%s_vl{v}_rr{r}.flac' % (snare, code)), (over, R, 'Samples/snare_14/%s/oh/%s_vl{v}_rr{r}.flac' % (snare, code))], s(SNARE)),
        (STICK, [2, 4], [1, 2, 3], .5, [(close, R, 'Samples/snare_14/sidestick/top/sn_ss_vl{v}_rr{r}.flac'), (over, R, 'Samples/snare_14/sidestick/oh/sn_ss_vl{v}_rr{r}.flac')], s(STICK)),
        (CLOSED, hats, [1, 2, 3, 4], .4, two('hihat_14/tc', 'ht_tc'), s(CLOSED, hp(280), pan(.25))),
        (PEDAL, [2, 4], [1, 2], .4, two('hihat_14/chik', 'ht_chik'), s(PEDAL, hp(280), pan(.25))),
        (OPEN, [2, 4, 6], [1, 2], 1.6, two('hihat_14/open', 'ht_open'), s(OPEN, hp(280), pan(.25))),
        (RIDE, [3, 6, 9], [1, 2], 3.0, two('ride_22/rd', 'rd'), s(RIDE, hp(250), pan(-.3))),
        (CRASH, [2, 5], [1, 2], 3.6, two('crash_17/cr', 'cr'), s(CRASH, hp(180), pan(-.25))),
    ]
    for note, t, top, side, secs in ((HIGH, 14, 6, .3, 1.1), (MID, 15, 7, .1, 1.2), (LOW, 18, 8, -.2, 1.4), (FLOOR, 22, 7, -.35, 1.6)):
        pieces.append((note, spread(top, 3), [1, 2], secs, two('tom_%d/center' % t, 't%d' % t), s(note, pan(side))))
    return pieces + extras()

def studio():
    toms = chain(eq(420, -6), eq(90, 3), eq(4500, 3), short(.35, .12))
    kit('studio', rusty(1, .22, shapes={KICK: chain(eq(62, 5, .9), eq(380, -9, .8), eq(4200, 8, .9), sat(1.5), short(.13, .06)), SNARE: chain(hp(90), eq(195, 3), eq(480, -4), eq(5200, 5, .7), sat(1.4), short(.16, .05)),
        STICK: chain(hp(200), eq(2200, 3)), CLOSED: chain(eq(9000, 3, .6)), HIGH: toms, MID: toms, LOW: toms, FLOOR: toms}))
def bigroom():
    # A room built from the overheads: a few hundred milliseconds of decaying noise, darker as it goes.
    t = np.arange(int(1.1 * SR)) / SR; ir = rng.standard_normal((len(t), 2)) * np.exp(-t / .16)[:, None]
    ir = filt(ir, 'lowpass', 5200); ir[:int(.012 * SR)] = 0; ir /= np.sqrt((ir ** 2).sum(axis=0))
    def room(amount): return lambda x: np.pad(x, ((0, int(.7 * SR)), (0, 0))) + amount * fftconvolve(np.pad(x, ((0, int(.7 * SR)), (0, 0))), ir, axes=0)[:len(x) + int(.7 * SR)]
    toms = chain(eq(380, -4), eq(80, 4), comp(.35), room(.55), lambda x: fade(x, len(x) / SR, .4))
    kit('bigroom', rusty(.6, .9, 'kick_24', 'rimshot', 6, {KICK: chain(eq(55, 5), eq(300, -5), eq(3500, 4), comp(.3), room(.4), lambda x: fade(x, 1.2, .5)), SNARE: chain(eq(180, 4), eq(4500, 3), comp(.45), room(.7), lambda x: fade(x, 1.4, .6)),
        STICK: room(.5), CLOSED: comp(.2), HIGH: toms, MID: toms, LOW: toms, FLOOR: toms}), .45)

def virtuosity(mics, name, finish=None, quality=.5, layers=4, extra=True):
    def m(piece, art, rr=True): return [(g, V, 'Samples/%s/%s/%s_%s_%s_vl{v}%s.flac' % (mic, piece, mic, piece, art, '_rr{r}' if rr else '')) for mic, g in mics.items()]
    def near(note, piece, art, tops, secs, *shape):   # these were played once per loudness, so neighbours serve as other takes
        out = []
        for i, l in enumerate(tops): out.append((note, i, l, piece, art, secs, chain(*shape)))
        return out
    p = [(KICK, [1, 2, 3, 4][-layers:], [1, 2, 3], .8, m('kick', 'snoff'), None), (CLOSED, [1, 2, 3, 4], [1, 2, 3, 4], .4, m('hh', 'closed'), hp(200)), (OPEN, [1, 2, 3], [1, 2], 1.8, m('hh', 'open'), hp(200)),
         (PEDAL, [1, 3], [1, 2], .4, m('hh', 'pedal'), hp(200)), (RIDE, [1, 2, 3], [1, 2], 3.2, m('ride', 'ride'), hp(150)), (CRASH, [1, 3], [1, 2], 3.6, m('crash', 'crash'), hp(120))]
    kits = p + [(SNARE, [8, 16, 23, 29, 35], [0, 1], .9, m('snare', 'center', False), None), (STICK, [6, 12], [0, 1], .5, m('snare', 'crossstick', False), None),
                (HIGH, [5, 10, 15], [0, 1], 1.3, m('htom', 'center', False), None), (MID, [5, 10, 15], [0, 1], 1.3, m('htom', 'offcenter', False), tune(-2.5)), (LOW, [5, 10, 15], [0, 1], 1.6, m('ltom', 'center', False), None), (FLOOR, [4, 8, 11], [0, 1], 1.7, m('ltom', 'offcenter', False), tune(-3.5))]
    return kits + (extras() if extra else [])

class Shift(str):
    """Lets a layer pattern without takes use the next loudness as its second take."""
    def format(self, v, r): return str(self).replace('{v}', str(v + r)) if '{r}' not in self else str(self).replace('{v}', str(v)).replace('{r}', str(r))
def shifted(pieces): return [(n, l, t, s, [(g, lib, Shift(pat)) for g, lib, pat in mics], f) for n, l, t, s, mics, f in pieces]

def jazz(): kit('jazz', shifted(virtuosity({'mid': 1, 'oh': .6, 'kickmic': .35, 'snaremic': .35}, 'jazz')))
def dusty():
    def worn(x, note):
        x = filt(x, 'lowpass', 9000); x = x / np.abs(x).max()
        if note == KICK: x = bell(x, 75, 6); x = shorten(x, .16, .05)
        if note == SNARE: x = bell(x, 210, 4); x = shorten(x, .17, .04)
        k = SR / 26040; pos = (np.floor(np.arange(len(x)) / k) * k).astype(int)   # an old sampler: 26 kHz, 12 bits
        x = np.round(drive(x, 1.9)[pos] * 1024) / 1024
        x = filt(x, 'lowpass', 10500)
        if note not in (KICK, SNARE): x = shorten(x, .5, .05)
        return x
    kit('dusty', shifted(virtuosity({'lofi': 1, 'mid': .4}, 'dusty')), .4, worn)

def brushes():
    def one(note, folder, stem, layers, secs, *shape, mics=None, takes=(1, 2)):
        return (note, layers, list(takes), secs, mics or [(1, S, 'Samples/%s/%s_vl{v}_rr{r}.wav' % (folder, stem))], chain(*shape) if shape else None)
    sn = [(1, S, 'Samples/snare_main/snare_hit_vl{v}_rr{r}_top.wav'), (.6, S, 'Samples/snare_main/snare_hit_vl{v}_rr{r}_btm.wav')]
    kit('brushes', [one(KICK, 'kick_buzz', 'buzz_kick_with_snare_buzz', [3, 6, 9, 11], .9, eq(60, 3), takes=(1, 2, 3)), one(SNARE, '', '', [3, 6, 9, 12], .9, eq(5000, 2), mics=sn, takes=(1, 2, 3)),
        one(STICK, 'cowbell', 'cowbell', [4, 8], .5, tune(5), short(.05), hp(300)), one(CLOSED, 'hat_closed', 'hh_closed', [3, 6, 9, 11], .4, hp(200), pan(.25), takes=(1, 2, 3, 4)), one(PEDAL, 'hat_foot', 'hh_foot', [4, 8], .4, hp(200), pan(.25)),
        one(OPEN, 'hat_open', 'hh_open', [4, 8, 12], 1.8, hp(200), pan(.25)), one(RIDE, 'ride', 'ride', [4, 8, 12], 3.2, hp(150), pan(-.3)), one(CRASH, 'crash', 'crash', [5, 11], 3.6, hp(120), pan(-.25)),
        one(HIGH, 'tom_vhi', 'tom_vhi', [3, 6, 9], 1.2, pan(.3)), one(MID, 'tom_mhi', 'tom_mhi', [3, 6, 9], 1.3, pan(.1)), one(LOW, 'tom_mlow', 'tom_mlow', [4, 8, 11], 1.5, pan(-.2)), one(FLOOR, 'tom_floor', 'tom_floor', [4, 8, 11], 1.7, pan(-.35))] + extras())

#==============================================================================
# Drum machines, worked out from how the originals make their sounds.
def tt(seconds): return np.arange(int(seconds * SR)) / SR
def sine(hz): return np.sin(2 * np.pi * np.cumsum(hz) / SR)
def noise(n): return rng.standard_normal(n)
def col(x): return x[:, None] if x.ndim == 1 else x
def squares(freqs, t, up=8):
    """The six cheap oscillators inside a drum machine's cymbals, without the digital grit."""
    tu = np.arange(len(t) * up) / (SR * up)
    return resample_poly(sum(np.sign(np.sin(2 * np.pi * f * tu + i)) for i, f in enumerate(freqs)), 1, up)[:len(t)] / len(freqs)
def band(x, lo, hi, order=2): return sosfilt(butter(order, [lo, hi], 'bandpass', fs=SR, output='sos'), x)
def high(x, hz, order=2): return sosfilt(butter(order, hz, 'highpass', fs=SR, output='sos'), x)
def low(x, hz, order=2): return sosfilt(butter(order, hz, 'lowpass', fs=SR, output='sos'), x)
METAL = [205.3, 304.4, 369.6, 522.7, 540.0, 800.0]

def clap(t, ring, tone=1100, gaps=(0, .0105, .021)):
    n = band(noise(len(t)), tone * .72, tone * 1.6) * 2.2 + .25 * high(noise(len(t)), 2500); e = np.zeros(len(t))
    for g in gaps: e = np.maximum(e, np.where(t >= g, np.exp(-(t - g) / .0042), 0))
    last = gaps[-1] + .0105; e = np.maximum(e, np.where(t >= last, np.exp(-(t - last) / ring), 0))
    return n * (e + .12 * np.where(t >= last, np.exp(-(t - last) / (ring * 3)), 0))
def hat808(t, ring, v): m = squares(METAL, t); return (high(band(m, 5500, 11500), 6500, 3) * 3 + .18 * high(noise(len(t)), 8000)) * np.exp(-t / ring) * (.7 + .3 * v)
def cym808(t, ring, v): m = squares(METAL, t); return band(m, 2600, 5200) * 1.2 * np.exp(-t / (ring * .45)) + high(m, 7000, 3) * 1.8 * np.exp(-t / ring) + .1 * high(noise(len(t)), 6000) * np.exp(-t / ring)

def k808(v, ring=.42, hz=49, d=1.15, click=.5):
    t = tt(min(2.4, ring * 5.5)); f = hz * (1 + (1.1 + .5 * v) * np.exp(-t / .0065) + .10 * np.exp(-t / .06)); x = sine(f) * np.exp(-t / (ring * (.8 + .25 * v))) * (1 - np.exp(-t / .0006))
    x += click * v * low(np.where(t < .0012, 1.0, 0.0), 3200) * np.exp(-t / .004)
    return drive(col(x), d + .5 * v)
def s808(v): t = tt(.6); return col(.62 * np.sin(2 * np.pi * 238 * t) * np.exp(-t / .028) + .55 * np.sin(2 * np.pi * 178 * t * (1 + .02 * np.exp(-t / .01))) * np.exp(-t / .055) + (.38 + .3 * v) * high(noise(len(t)), 1500) * np.exp(-t / (.055 + .03 * v)))
def tom808(hz): return lambda v: col(sine(hz * (1 + .28 * np.exp(-tt(1.4) / .035))) * np.exp(-tt(1.4) / (.15 + 12 / hz)) + .10 * band(noise(len(tt(1.4))), 200, 1500) * np.exp(-tt(1.4) / .05))
def cow(v): t = tt(.7); m = squares([540, 800], t); return col(band(m, 500, 2900) * (np.exp(-t / .012) + .45 * np.exp(-t / .11)))
def rim(v): t = tt(.12); return drive(col((np.sin(2 * np.pi * 1667 * t) + .7 * np.sin(2 * np.pi * 455 * t)) * np.exp(-t / .006) + .3 * high(noise(len(t)), 2000) * np.exp(-t / .002)), 2.2)
def maraca(v): t = tt(.12); return col(high(noise(len(t)), 5200, 3) * np.exp(-t / .016) * (1 - np.exp(-t / .004)))

def k909(v, ring=.17):
    t = tt(.9); f = 50 * (1 + (3.4 + 1.2 * v) * np.exp(-t / .011) + .55 * np.exp(-t / .045)); x = sine(f) * np.exp(-np.maximum(0, t - .04) / ring) * (1 - np.exp(-t / .0004))
    x += (.10 + .30 * v) * band(noise(len(t)), 1200, 6500) * np.exp(-t / .0035); return bell(drive(col(x), 1.9 + v), 3500, 3)
def s909(v):
    t = tt(.6); a = sine(188 * (1 + .9 * np.exp(-t / .009))) * np.exp(-t / .055) + .7 * sine(330 * (1 + .5 * np.exp(-t / .007))) * np.exp(-t / .035)
    n = noise(len(t)); return drive(col(.62 * a + (.42 + .3 * v) * high(low(n, 9500), 900) * np.exp(-t / (.085 + .035 * v)) + .25 * band(n, 3000, 8000) * np.exp(-t / .012)), 1.5)
def tom909(hz): return lambda v: drive(col(sine(hz * (1 + .75 * np.exp(-tt(1.0) / .025) + .12 * np.exp(-tt(1.0) / .15))) * np.exp(-tt(1.0) / .16) + .16 * band(noise(len(tt(1.0))), 400, 4000) * np.exp(-tt(1.0) / .012)), 1.5)

def six_bit(x, hz=26000):
    k = SR / hz; pos = (np.floor(np.arange(len(x)) / k) * k).astype(int); y = x / np.abs(x).max(); y = np.sign(y) * np.log1p(40 * np.abs(y)) / np.log(41)
    y = np.round(y[pos] * 32) / 32; return np.sign(y) * (np.exp(np.abs(y) * np.log(41)) - 1) / 40
def recorded(path, secs, *shape):
    fetch([(R, path)]); return fade(trim(chain(*shape)(mono(load(R, path, secs + .5))), -30), secs, secs * .6)

def machine(name, sounds, takes=2, layers=(.45, .75, 1.0), space=.0):
    p = Pack(name, 2, .5)
    for note, f, side in sounds:
        for li, v in enumerate(layers):
            hits = [stereo(col(f(v))) for _ in range(takes)]; hits = [fade(pan(side)(filt(h, 'highpass', 22)), len(h) / SR, len(h) / SR * .3) for h in hits]; top = np.mean([np.abs(h).max() for h in hits])
            for t, h in enumerate(hits): p.add(h, note, li, t, LEVELS[note] / top)
    p.save()

def tr808():
    machine('eight', [(KICK, k808, 0), (SNARE, s808, 0), (STICK, rim, .1), (CLAP, lambda v: col(clap(tt(.7), .06)), 0), (CLOSED, lambda v: hat808(tt(.18), .022, v), .12), (PEDAL, lambda v: hat808(tt(.15), .016, v), .12), (OPEN, lambda v: hat808(tt(1.0), .17, v), .12),
        (RIDE, lambda v: cym808(tt(1.6), .28, v), -.2), (CRASH, lambda v: cym808(tt(2.8), .65, v), -.2), (HIGH, tom808(165), .3), (MID, tom808(122), .05), (LOW, tom808(92), -.15), (FLOOR, tom808(70), -.3), (BELL, cow, .2), (SHAKER, maraca, .35), (TAMB, maraca, -.3)])
def tr909():
    hat, ohat = 'Samples/hihat_14/tc/cl/ht_tc_vl6_rr1.flac', 'Samples/hihat_14/open/cl/ht_open_vl5_rr1.flac'
    crisp = chain(hp(4200), tune(2)); c = six_bit(recorded(hat, .3, crisp)); o = six_bit(recorded(ohat, 1.0, crisp)); r = six_bit(recorded('Samples/ride_22/rd/cl/rd_vl8_rr1.flac', 2.2, hp(2500))); cr = six_bit(recorded('Samples/crash_17/cr/cl/cr_vl5_rr1.flac', 2.8, hp(2200)))
    def of(x, ring): return lambda v: shorten(filt(x, 'lowpass', 9000 + 9000 * v), ring, .01)
    machine('nine', [(KICK, k909, 0), (SNARE, s909, 0), (STICK, rim, .1), (CLAP, lambda v: col(clap(tt(.7), .075, 1250)), 0), (CLOSED, of(c, .035), .12), (PEDAL, of(c, .022), .12), (OPEN, of(o, .19), .12), (RIDE, of(r, .6), -.2), (CRASH, of(cr, .9), -.2),
        (HIGH, tom909(170), .3), (MID, tom909(125), .05), (LOW, tom909(92), -.15), (FLOOR, tom909(70), -.3), (BELL, cow, .2), (SHAKER, maraca, .35), (TAMB, maraca, -.3)])
def trap():
    def kick(v): x = k808(v, .16, 52, 2.6, .9); return bell(x, 90, 2)
    def snare(v): t = tt(.5); return drive(s909(v)[:len(t)] * .8 + col(clap(t, .05, 1700)) * .45 + col(high(noise(len(t)), 4500) * np.exp(-t / .06)) * .3, 1.8)
    def cl(v): t = tt(.7); return drive(col(clap(t, .055, 1500, (0, .007, .016)) + .35 * high(noise(len(t)), 5000) * np.exp(-t / .05)), 1.6)
    def ch(v): t = tt(.12); return col((hat808(t, .013, v) + .35 * high(noise(len(t)), 9500, 3) * np.exp(-t / .011)))
    def oh(v): t = tt(.7); return col(hat808(t, .12, v) + .22 * high(noise(len(t)), 9000, 3) * np.exp(-t / .11))
    machine('trap', [(KICK, kick, 0), (SNARE, snare, 0), (STICK, rim, .1), (CLAP, cl, 0), (CLOSED, ch, .08), (PEDAL, ch, .08), (OPEN, oh, .08), (RIDE, lambda v: cym808(tt(1.6), .3, v), -.2), (CRASH, lambda v: cym808(tt(3), .8, v), -.2),
        (HIGH, tom808(185), .3), (MID, tom808(138), .05), (LOW, tom808(103), -.15), (FLOOR, tom808(77), -.3), (BELL, cow, .2), (SHAKER, maraca, .35), (TAMB, maraca, -.3)])
def iron():
    # Real drums struck in a room full of sheet metal.
    t = np.arange(int(.9 * SR)) / SR; modes = 180 * np.cumprod(np.r_[1, rng.uniform(1.09, 1.33, 17)]); ir = sum(np.sin(2 * np.pi * f * t + i) * np.exp(-t / (.32 / (1 + i * .16))) for i, f in enumerate(modes) if f < 9000)
    ir2 = sum(np.sin(2 * np.pi * f * 1.013 * t + 2 * i) * np.exp(-t / (.32 / (1 + i * .16))) for i, f in enumerate(modes) if f < 9000); ir = np.stack([ir, ir2], 1); ir /= np.sqrt((ir ** 2).sum(axis=0))
    def metal(wet, amount, ring): return lambda x: shorten(drive((lambda y: y / np.abs(y).max())(np.pad(x, ((0, int(.5 * SR)), (0, 0))) + wet * fftconvolve(np.pad(x, ((0, int(.5 * SR)), (0, 0))), ir, axes=0)[:len(x) + int(.5 * SR)]), amount), ring, .05)
    toms = metal(.45, 3, .4); kit('iron', rusty(1, .4, shapes={KICK: chain(eq(50, 7), tune(-2), metal(.18, 4, .25)), SNARE: chain(tune(-3), metal(.4, 4, .28)), STICK: metal(.8, 2, .2), CLOSED: chain(tune(-3), metal(.12, 2.5, .06)), PEDAL: metal(.15, 2.5, .06), OPEN: chain(tune(-3), metal(.15, 2.5, .5)), RIDE: chain(tune(-4), metal(.2, 2, .9)), CRASH: chain(tune(-5), metal(.15, 2.5, 1.2)), HIGH: toms, MID: toms, LOW: toms, FLOOR: toms}), .42)

KITS = {'studio': studio, 'bigroom': bigroom, 'jazz': jazz, 'brushes': brushes, 'dusty': dusty, 'eight': tr808, 'nine': tr909, 'trap': trap, 'iron': iron}

#==============================================================================
def keys(name, zones, ch, seconds, quality, shape=None, loop=None, level=.16, even=.7):
    """zones: (midi note, [(lib, path) per layer])"""
    fetch([z for _, ls in zones for z in ls]); p = Pack(name, ch, quality); report = []; rows = []
    for g, ls in zones:
        for li, (lib, path) in enumerate(ls):
            x = load(lib, path, seconds + 1.5); x = x if ch == 2 else mono(x); x = filt(x, 'highpass', 30)
            if shape: x = shape(x, g)
            x = trim(x, -36); hz = pitch_of(x, g); note = 69 + 12 * np.log2(hz / 440)
            # Bells and hard hits fool the measurement. The same key can't be out of tune with itself.
            if li == 0: base = note = note if abs(note - g) < .3 else g
            elif abs(note - base) > .06: note = base
            report.append((note - g) * 100); mark = (0, 0)
            if loop: x, a, b = looped(x, *loop); mark = (a, b)
            else: x = fade(x, seconds * (1 if g < 72 else .75), 1.6)
            a, b = (int(.6 * SR), int(1.6 * SR)) if loop else (int(.01 * SR), int(.5 * SR)); rows.append([x, note, li, mark, np.sqrt((x[a:b] ** 2).mean())])
    for li in {r[2] for r in rows}:
        mean = np.exp(np.mean([np.log(r[4]) for r in rows if r[2] == li]))
        for r in rows:
            if r[2] == li: p.add(r[0], r[1], li, 0, level / (r[4] ** even * mean ** (1 - even)), r[3])
    print('    tuning corrected by %.0f to %.0f cents' % (min(report), max(report))); p.save()

def listing(lib):
    path = os.path.join(ROOT, 'build', 'src', lib + '.txt')
    if not os.path.exists(path):
        import json
        repo, commit = LIBS[lib]; tree = json.load(urllib.request.urlopen('https://api.github.com/repos/%s/git/trees/%s?recursive=1' % (repo, commit)))
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, 'w') as f: f.write('\n'.join(e['path'] for e in tree['tree'] if e['type'] == 'blob'))
    return [l.strip().replace('\ufeff', '') for l in open(path, encoding='utf-8-sig')]

def rhodes():
    z = {}
    for f in listing('rhodes'):
        if f.startswith('jRhodes3d-mono/') and f.endswith('.flac'): n, l = int(f.split('_')[1]), int(f[-6]); z.setdefault(n, {})[l] = f
    zones = [(n, [('rhodes', v[l]) for l in (sorted(v)[max(0, len(v) // 5)], sorted(v)[len(v) // 2], sorted(v)[-1])]) for n, v in sorted(z.items())]
    keys('rhodes', zones, 1, 7, .45, level=.17)
def grand():
    have = {f.split('_')[2]: f for f in listing('vcsl') if 'Grand Piano, Kawai/Sustains/' in f}; use = 'D#0 A0 D#1 A1 D2 F#2 A#2 D3 F#3 A#3 D4 F#4 A#4 D#5 A5 D#6'.split()   # this library, and the next two, name notes an octave low
    base = 'Chordophones/Zithers/Grand Piano, Kawai/Sustains/GPiano_sus_%s_v%d_rr1_Player.wav'; files = set(listing('vcsl'))
    keys('grand', [(midi(n, 12), [('vcsl', base % (n, l)) for l in (2, 4) if base % (n, l) in files]) for n in use if n in have], 2, 6, .42, level=.15)
def felt():
    path = 'Chordophones/Zithers/Upright Piano, Knight/Sustains/Player_vl1_rr1_%s.wav'; files = set(listing('vcsl')); use = [n for n in 'F0 B0 F1 A1 C#2 F2 A2 C#3 F3 A3 C#4 F4 A4 C#5 F5 A5 C#6'.split() if path % n in files]
    soft = lambda x, g: bell(filt(x, 'lowpass', min(9000, 1400 + 440 * 2 ** ((g - 69) / 12) * 3.2), 1), 220, 2)
    keys('felt', [(midi(n, 12), [('vcsl', path % n)]) for n in use], 2, 5.5, .4, soft, level=.17)
def guitar():
    z = [(int(f.split('_')[1]), [('gm', f)]) for f in listing('gm') if '026-Acoustic Guitar (steel)/MartinGM2_' in f]; keys('guitar', sorted(z), 1, 5, .5, lambda x, g: bell(x, 200, -3), level=.15)
def vibes():
    names = sorted({f.split('_')[2] for f in listing('vcsl') if 'Vibraphone/Soft Mallets/' in f}, key=midi); fs = [f for f in listing('vcsl') if 'Vibraphone/Soft Mallets/' in f]
    keys('vibes', [(midi(n, 12), [('vcsl', f) for f in sorted(fs) if '_%s_' % n in f]) for n in names], 1, 5, .45, level=.15)
def fm():
    fs = [f for f in listing('vcsl') if 'TX81Z/FM Piano/' in f and f.endswith('.wav')]; names = sorted({f.split('_')[1] for f in fs}, key=midi)
    keys('fm', [(midi(n), [('vcsl', 'Electrophones/TX81Z/FM Piano/FMPiano_%s_vl%d.wav' % (n, l)) for l in (1, 2, 3)]) for n in names if 30 <= midi(n) <= 92], 1, 5, .42, level=.15)
def strings():
    z = []
    for n in 'C1 E1 G1 B1 D2 F2'.split(): z.append((midi(n, 12), [('vsco', 'Strings/Cello Section/susvib/susvib_%s_v1_1.wav' % n)]))
    for n in 'G2 B2 D3 F3 A3'.split(): z.append((midi(n, 12), [('vsco', 'Strings/Viola Section/susvib/ViolaEns_susvib_%s_v1_1.wav' % n)]))
    for n in 'C4 E4 G4 B4 D5'.split(): z.append((midi(n, 12), [('vsco', 'Strings/Violin Section/susVib/VlnEns_susVib_%s_v1.wav' % n)]))
    keys('strings', z, 2, 5, .42, loop=(1.6, 3.6, .5), level=.13)
KEYS = {'rhodes': rhodes, 'grand': grand, 'felt': felt, 'fm': fm, 'guitar': guitar, 'vibes': vibes, 'strings': strings}

if __name__ == '__main__':
    every = {**BASS, **KITS, **KEYS}
    for n in sys.argv[1:] or every:
        try: every[n]()
        except Exception as e:
            if len(sys.argv) == 2: raise
            print('FAILED %s: %s: %s' % (n, type(e).__name__, e), flush=True)
