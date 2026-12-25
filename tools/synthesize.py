"""
Speak the vocabulary with many synthetic voices:
    python synthesize.py <voices dir> <out dir> <part> <parts> [text,text,... or phrases]
The last argument limits it to new texts, so that earlier clips can be kept.
<voices dir> holds Piper voices (huggingface.co/rhasspy/piper-voices): ru_RU-*.onnx and
libritts_r.onnx, an English voice with 904 speakers that also copes with Russian sounds.
ruslan and the last speakers of libritts_r are kept out of training, for testing.
"""
import glob, os, sys
import numpy as np, onnxruntime, soxr
from piper_tts.config import SynthesisConfig
from piper_tts.voice import PiperVoice
from words import COMMANDS, LOOKALIKES, PHRASES

voices, out, part, parts = sys.argv[1], sys.argv[2], int(sys.argv[3]), int(sys.argv[4])
TEST_VOICE, TEST_SPEAKERS = 'ruslan', 850

jobs = []       # voice file, speaker, text, class, split
russian = sorted(glob.glob(voices + '/ru_RU-*.onnx')); multi = voices + '/libritts_r.onnx'
for name, texts in list(COMMANDS.items()) + [('_other', LOOKALIKES)]:
    other = name == '_other'
    for k, text in enumerate(texts):
        share = 1 if other else len(texts)
        for v in russian:
            test = TEST_VOICE in v
            jobs += [(v, None, text, name, 2 if test else 0)] * ((3 if other else 42 // share) if test else (30 if other else 300 // share))
        if other:
            jobs += [(multi, (k * 37 + i * 9) % TEST_SPEAKERS, text, name, 0) for i in range(100)]
            jobs += [(multi, TEST_SPEAKERS + (k * 7 + i) % 54, text, name, 2) for i in range(3)]
        else:
            jobs += [(multi, s, text, name, 0) for s in range(TEST_SPEAKERS) for i in range(2) if (s * 2 + i) % share == k]
            jobs += [(multi, s, text, name, 2) for s in range(TEST_SPEAKERS, 904) if s % share == k]
only = sys.argv[5].split(',') if len(sys.argv) > 5 else None
if only: jobs = [j for j in jobs if j[2] in only]
if not only or 'phrases' in only:       # fluent "рамка, часы": voice, speaker, text, class, split
    for k, (name, text) in enumerate(PHRASES):
        for v in russian: jobs += [(v, None, text, name, 2 if TEST_VOICE in v else 0)] * (15 if TEST_VOICE in v else 45)
        jobs += [(multi, (k * 53 + i * 7) % TEST_SPEAKERS, text, name, 0) for i in range(120)]
        jobs += [(multi, TEST_SPEAKERS + (k * 7 + i) % 54, text, name, 2) for i in range(10)]
phrases = {text for _, text in PHRASES}; whole = []
jobs = sorted(jobs[part::parts], key=lambda j: j[0]); rng = np.random.default_rng(100 + part)
loaded, model, clips, meta, phonemes = None, None, [], [], {}
one = onnxruntime.SessionOptions(); one.intra_op_num_threads = one.inter_op_num_threads = 1     # run several parts instead


def save():
    os.makedirs(out, exist_ok=True)
    if whole: np.savez(f'{out}/phrases{part}.npz', audio=np.concatenate([a for a, _ in whole]), length=np.array([len(a) for a, _ in whole]), meta=np.array([m for _, m in whole]))
    np.savez(f'{out}/synth{"-more" if only else ""}{part}.npz', audio=np.concatenate(clips), length=np.array([len(c) for c in clips]), meta=np.array(meta))


for n, (path, speaker, text, name, split) in enumerate(jobs):
    if n % 200 == 199: print(f'part {part}: {n + 1} of {len(jobs)}', flush=True)
    if path != loaded:
        model, loaded = PiperVoice.load(path), path; phonemes = {}
        model.config.espeak_voice = 'ru'        # an English voice would spell Russian words letter by letter
        model.session = onnxruntime.InferenceSession(path, one, providers=['CPUExecutionProvider'])
    if text not in phonemes: phonemes[text] = [c for s in model.phonemize(text) for c in s]
    ph = phonemes[text]
    cfg = SynthesisConfig(speaker_id=speaker, length_scale=float(rng.uniform(0.8, 1.45)), noise_scale=float(rng.uniform(0.4, 0.9)), noise_w_scale=float(rng.uniform(0.4, 1.1)))
    a = np.asarray(model.phoneme_ids_to_audio(model.phonemes_to_ids(ph), cfg)).ravel().astype(np.float32)
    a = soxr.resample(a, model.config.sample_rate * float(rng.uniform(0.88, 1.14)), 16000)      # also shifts the pitch
    a /= np.abs(a).max() + 1e-9
    e = np.sqrt(np.convolve(a ** 2, np.ones(160) / 160, 'same')); k = np.flatnonzero(e > 0.02)
    if len(k) < 1600: continue
    a = a[max(0, k[0] - 160):k[-1] + 320]
    kind = ''
    if text in phrases:
        if split == 2: whole.append(((a * 20000).astype(np.int16), (name, text, os.path.basename(path)[:-5] + f':{speaker}')))
        a = a[-20000:]; kind = 'phrase/'        # its end is what the network sees when the word is complete
    if len(a) > 20000: continue         # longer than the window
    clips.append((a * 20000).astype(np.int16)); meta.append((name, text, kind + os.path.basename(path)[:-5] + f':{speaker}', split))
save()
print(len(clips), 'clips of', len(jobs), 'median length %.2f s' % (np.median([len(c) for c in clips]) / 16000))
