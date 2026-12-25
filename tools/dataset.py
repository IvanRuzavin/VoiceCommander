"""
Build the training set, <out>.clips.npy and <out>.meta.npz:
    python dataset.py --synth <dir> --words <ru.tar.gz> --splits <ru_splits.tar.gz>
                      --english <speech_commands_v0.02.tar.gz> [--own <dir>] --out <out>
Words: Multilingual Spoken Words Corpus, Russian (CC BY 4.0),
       storage.googleapis.com/public-datasets-mswc/{audio,splits}/ru.tar.gz
English: Google Speech Commands v0.02 (CC BY 4.0), used as other speech and for background noise.
Own: recordings made with record_voice.py.
"""
import argparse, collections, csv, glob, io, os, tarfile, time, wave
import numpy as np, soundfile, soxr
from words import CLASSES, COMMANDS, LOOKALIKES

ap = argparse.ArgumentParser()
for a in ('synth', 'words', 'splits', 'english', 'own', 'out'): ap.add_argument('--' + a)
args = ap.parse_args()
LEN, OTHER = 21000, CLASSES.index('_other'); t0 = time.time()
X = np.lib.format.open_memmap(args.out + '.clips.npy', 'w+', np.int16, (132000, LEN))
Y, S, L, SRC, noise = [], [], [], [], []


def add(a, y, split, src):
    a = a[:LEN - 1000]; X[len(Y), (LEN - len(a)) // 2:][:len(a)] = a
    Y.append(y); S.append(split); L.append(len(a)); SRC.append(src)


def utterances(x):
    """Split a recording at its pauses."""
    x = x.astype(np.float32) - x.mean(); hop = 160
    e = np.sqrt((x[:len(x) // hop * hop].reshape(-1, hop) ** 2).mean(1)); e = np.convolve(e, np.ones(5) / 5, 'same')
    loud = np.flatnonzero(e > max(3 * np.percentile(e, 20), 0.08 * np.percentile(e, 99)))
    for g in np.split(loud, np.flatnonzero(np.diff(loud) > 35) + 1):
        if 20 <= len(g) <= 125: yield x[max(0, g[0] - 6) * hop:(g[-1] + 7) * hop].astype(np.int16)


for f in sorted(glob.glob(args.synth + '/synth*.npz')):
    z = np.load(f); audio, end = z['audio'], np.cumsum(z['length'])
    for (name, _, voice, split), n, e in zip(z['meta'], z['length'], end): add(audio[e - n:e], CLASSES.index(name), int(split), 'synth:' + voice)
print(len(Y), 'synthetic', flush=True)

for f in sorted(glob.glob((args.own or '-') + '/*.npy')):
    parts = list(utterances(np.load(f))); name = os.path.basename(f).rsplit('-', 1)[0]
    for i, a in enumerate(parts): add(a, CLASSES.index(name), 2 if i % 5 == 4 else 0, 'own')
    print(os.path.basename(f), len(parts), 'utterances', flush=True)

said = {t: c for c, ts in COMMANDS.items() for t in ts}
with tarfile.open(args.splits) as t:
    split = {r['LINK'].split('/')[-1] + r['WORD']: r['SET'] for r in csv.DictReader(io.TextIOWrapper(t.extractfile('ru_splits.csv'), 'utf8'))}
count = collections.Counter(); real = 0
with tarfile.open(args.words, 'r|gz') as t:
    for m in t:
        if not m.name.endswith('.opus'): continue
        word, link = m.name.split('/')[-2:]
        if len(Y) > 112000 and word not in said: continue
        if count[word] >= (10000 if word in said else 400 if word in LOOKALIKES else 6): continue
        a, rate = soundfile.read(io.BytesIO(t.extractfile(m).read()), dtype='float32')
        a = soxr.resample(a, rate, 16000) * 32767; count[word] += 1
        test = split.get(link + word) == 'TEST'
        # Half of the real recordings of our own words are the reality check. The others are needed in
        # training: otherwise the network learns that a real voice never says a command.
        if word in said: test = count[word] % 2 == 0
        add(np.clip(a, -32768, 32767).astype(np.int16), CLASSES.index(said[word]) if word in said else OTHER, 2 if test else 0, 'real'); real += 1
print(real, 'real Russian words,', {k: v for k, v in ((CLASSES.index(said[w]), count[w]) for w in said if count[w])}, f'{time.time() - t0:.0f}s', flush=True)

n = 0
with tarfile.open(args.english, 'r|gz') as t:
    for i, m in enumerate(t):
        if not m.name.endswith('.wav'): continue
        bg = '_background_noise_' in m.name
        if not bg and (i % 8 or n >= 14000): continue
        with wave.open(io.BytesIO(t.extractfile(m).read())) as w: a = np.frombuffer(w.readframes(w.getnframes()), np.int16)
        if bg: noise.append(a)
        else: add(a, OTHER, 0, 'english'); n += 1
X.flush()
np.savez(args.out + '.meta.npz', Y=np.array(Y), S=np.array(S), L=np.array(L), src=np.array(SRC), classes=np.array(CLASSES), noise=np.concatenate(noise))
print(len(Y), 'clips', dict(collections.Counter(CLASSES[y] for y in Y)), f'{time.time() - t0:.0f}s')
