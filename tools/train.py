"""
Train the keyword model on the set built by dataset.py and write src/kws_model.h.
    python train.py --data <out of dataset.py> --noise room1.npy room2.npy
"""
import argparse, os, time
import numpy as np, torch, torch.nn as nn, torch.nn.functional as F
import features as fe

ap = argparse.ArgumentParser()
ap.add_argument('--data', required=True); ap.add_argument('--epochs', type=int, default=40)
ap.add_argument('--out', default=os.path.join(os.path.dirname(__file__), '..', 'src', 'kws_model.h'))
ap.add_argument('--ckpt', default='kws.pt')
ap.add_argument('--noise', nargs='*', default=[], help='recordings from tools/record_noise.py')
args = ap.parse_args()
dev = 'cuda' if torch.cuda.is_available() else 'cpu'
torch.manual_seed(1); rng = np.random.default_rng(1)




z = np.load(args.data + '.meta.npz'); classes = [str(c) for c in z['classes']]
Y, S, src = torch.from_numpy(z['Y']).long(), z['S'], z['src']; length = torch.from_numpy(z['L']).long()
X = torch.from_numpy(np.load(args.data + '.clips.npy', mmap_mode='c'))[:len(S)]
N, OTHER, SILENCE = X.shape[1], classes.index('_other'), classes.index('_silence')
noise = torch.from_numpy(z['noise'].astype(np.float32)).to(dev)
window = torch.from_numpy(fe.hann()).to(dev); mel = torch.from_numpy(fe.mel_matrix()).to(dev)


def feats(x):
    f = x.unfold(1, fe.WINDOW, fe.HOP)[:, :fe.FRAMES] * window
    p = torch.fft.rfft(f, fe.FFT).abs() ** 2
    m = torch.log(p @ mel.T / fe.WINDOW + fe.LOG_FLOOR)
    return m - m.mean((1, 2), keepdim=True)


room = [np.load(f).astype(np.float32) for f in args.noise]
room = torch.from_numpy(np.concatenate(room)).to(dev) if room else None


def noise_batch(n):
    i = torch.randint(0, len(noise) - N, (n, 1), device=dev) + torch.arange(N, device=dev)
    return noise[i]


def knocks(n):
    """Key presses, taps, things put down: 1..5 decaying bursts. Without them a knock reads as "up"."""
    out = torch.zeros(n, N, device=dev); u = lambda: torch.rand(n, 1, device=dev)
    for k in range(5):
        t = torch.arange(N, device=dev)[None] - u() * (N + 1000) + 1000
        f = 150 * 30 ** u(); tau = 16000 * 0.004 * 25 ** u(); attack = 16000 * 0.001 * 10 ** u()
        env = torch.exp(-t.clamp(min=0) / tau) * (t / attack).clamp(0, 1)
        tone = torch.sin(2 * np.pi * f * t / 16000) + 0.6 * u() * torch.sin(2 * np.pi * f * (1.3 + 2 * u()) * t / 16000)
        out += env * (tone + u() ** 2 * 2 * torch.randn(n, N, device=dev)) * 10 ** (u() * 2.2 + 1.3) * (u() < (1.0 if k == 0 else 0.4))
    return out


def quiet_batch(n):
    """Rooms where nobody speaks: coloured noise of every slope, half of it from the real board."""
    s = torch.fft.rfft(torch.randn(n, N, device=dev)); f = torch.arange(s.shape[1], device=dev).clamp(min=20) / 1000
    x = torch.fft.irfft(s * f[None] ** (-torch.rand(n, 1, device=dev) * 1.5), N)
    swell = F.interpolate(torch.rand(n, 1, 9, device=dev) * 1.5 - 0.75, N, mode='linear')[:, 0].exp()
    x = x * swell; x = x / rms(x) * 10 ** (torch.rand(n, 1, device=dev) * 1.8 + 0.7)     # rms 5..316
    if room is not None:
        i = torch.randint(0, len(room) - N, (n, 1), device=dev) + torch.arange(N, device=dev)
        x = torch.where(torch.rand(n, 1, device=dev) < 0.5, room[i] * 10 ** (torch.rand(n, 1, device=dev) * 1.2 - 0.4), x)
    return x + knocks(n) * (torch.rand(n, 1, device=dev) < 0.5)


def rms(x): return x.pow(2).mean(1, keepdim=True).sqrt() + 1.0


def moved(x, shift):
    i = torch.arange(N, device=dev)[None] - shift
    return torch.where((i >= 0) & (i < N), x.gather(1, i.clamp(0, N - 1)), torch.zeros((), device=dev))


def other_voice(x, l):
    """Speak faster or slower with a higher or lower voice, around the middle of the clip."""
    r = torch.maximum(0.8 + 0.45 * torch.rand(len(x), device=dev), l / (fe.SAMPLES - 400.0))
    i = (torch.arange(N, device=dev)[None] - N / 2) * r[:, None] + N / 2
    a = i.floor().long(); f = i - a; ok = (a >= 0) & (a < N - 1); a = a.clamp(0, N - 2)
    return torch.where(ok, x.gather(1, a) * (1 - f) + x.gather(1, a + 1) * f, torch.zeros((), device=dev)), (l / r).long()


def other_microphone(x):
    """A random smooth frequency response, sometimes without the highs. Also hides where a clip came from."""
    n = len(x); s = torch.fft.rfft(x); k = s.shape[1]
    db = F.interpolate(torch.randn(n, 1, 9, device=dev) * 5, k, mode='linear')[:, 0]
    top = 3000 + 5000 * torch.rand(n, 1, device=dev); hz = torch.linspace(0, 8000, k, device=dev)[None]
    db = db - ((hz - top).clamp(min=0) / 25).clamp(max=60) * (torch.rand(n, 1, device=dev) < 0.4)
    return torch.fft.irfft(s * 10 ** (db / 20), N)


def echo(x):
    """A room: direct sound plus a decaying random tail."""
    n = len(x); t = torch.arange(8000, device=dev)[None] / 16000
    h = torch.randn(n, 8000, device=dev) * torch.exp(-t * 6.9 / (0.08 + 0.5 * torch.rand(n, 1, device=dev))) * (t > 0.002)
    h = h / h.pow(2).sum(1, keepdim=True).sqrt() * 10 ** (torch.rand(n, 1, device=dev) * 1.1 - 1.1) * (torch.rand(n, 1, device=dev) < 0.7)
    h[:, 0] = 1
    return torch.fft.irfft(torch.fft.rfft(x, 32768) * torch.fft.rfft(h, 32768), 32768)[:, :N]


def augment(x, y, l, other, phrase):
    """l: length of the word; other: clips of other speech to put next to it; phrase: clip is "рамка, <word>"."""
    x, l = other_voice(x, l); n = len(x); u = lambda: torch.rand(n, 1, device=dev); l = l[:, None]
    slack = (fe.SAMPLES - l).clamp(min=0) / 2 + 0.04 * l
    x = x * 10 ** (u() * 0.3)
    # A continuous stream also shows half words: those must not count as the word.
    cut = (u() < 0.12) & ~phrase[:, None]; side = torch.where(u() < 0.75, 1, -1)
    far = (fe.SAMPLES / 2 - l / 2 + l * (0.4 + 0.5 * u())) * side
    x = moved(x, torch.where(cut, far, (u() * 2 - 1) * slack).long())
    y = torch.where(cut[:, 0], OTHER, y)
    # Speech goes on: another word right before or after, mostly for the "other" class.
    more = (u() < torch.where(y[:, None] == OTHER, 0.5, 0.3))
    x = x + more * moved(other, (torch.where(u() < 0.6, -1, 1) * (fe.SAMPLES / 2 + l / 2) * (0.75 + 0.25 * u())).long())
    x = other_microphone(echo(x))
    quiet = torch.rand(n, device=dev) < 0.12; y = torch.where(quiet, SILENCE, y)
    x = torch.where(quiet[:, None], torch.zeros_like(x), x)
    # Random microphone colouring: a one-tap filter, brighter or duller.
    k = torch.rand(n, 1, device=dev) * 1.2 - 0.6
    x = x + k * F.pad(x, (1, 0))[:, :-1]
    nb = noise_batch(n); snr = torch.rand(n, 1, device=dev) * 30 + 2
    level = torch.where(quiet[:, None], torch.full_like(snr, 300.0), rms(x)) * 10 ** (-snr / 20)
    x = x + nb / rms(nb) * level * (torch.rand(n, 1, device=dev) < 0.8)
    x = x * 10 ** ((torch.rand(n, 1, device=dev) * 40 - 34) / 20)          # -34..+6 dB
    q = quiet_batch(n); still = quiet & (torch.rand(n, device=dev) < 0.7)
    x = torch.where(still[:, None], q, x + q * (torch.rand(n, 1, device=dev) < 0.3) * 0.5)
    x = x + torch.randn_like(x) * (torch.rand(n, 1, device=dev) * 15)      # the board's own noise floor
    return x.clamp(-32768, 32767), y


class Block(nn.Module):
    def __init__(s, i, o, stride):
        super().__init__()
        s.c1 = nn.Conv1d(i, o, 9, stride, 4, bias=False); s.b1 = nn.BatchNorm1d(o)
        s.c2 = nn.Conv1d(o, o, 9, 1, 4, bias=False); s.b2 = nn.BatchNorm1d(o)
        s.cs = nn.Conv1d(i, o, 1, stride, bias=False); s.bs = nn.BatchNorm1d(o)

    def forward(s, x):
        return F.relu(s.b2(s.c2(F.relu(s.b1(s.c1(x))))) + s.bs(s.cs(x)))


class Net(nn.Module):
    def __init__(s, n, w=(24, 36, 48, 72)):
        super().__init__()
        s.c0 = nn.Conv1d(fe.MELS, w[0], 3, 1, 1, bias=False); s.b0 = nn.BatchNorm1d(w[0])
        s.blocks = nn.ModuleList(Block(w[i], w[i + 1], 2) for i in range(3))
        s.fc = nn.Linear(w[3], n)

    def forward(s, m):
        x = F.relu(s.b0(s.c0(m.transpose(1, 2))))
        for b in s.blocks: x = b(x)
        return s.fc(F.dropout(x.mean(2), 0.3, s.training))


net = Net(len(classes)).to(dev)
opt = torch.optim.AdamW(net.parameters(), 3e-3, weight_decay=1e-3)
is_phrase = torch.from_numpy(np.char.find(src, 'phrase/') >= 0)
train = np.where(S == 0)[0]; bs = 256; steps = 240
# Half of every batch are the commands, evenly; real recordings count 15 times, phrases 4 times.
ty = z['Y'][train]; weight = np.where(ty == OTHER, 0.5 / max(1, (ty == OTHER).sum()), 0.0)
for c in range(OTHER):
    k = ty == c; g = np.where(np.isin(src[train][k], ('own', 'real')), 15.0, np.where(is_phrase.numpy()[train][k], 4.0, 1.0)); weight[k] = 0.5 / OTHER * g / g.sum()
k = (ty == OTHER) & np.char.startswith(src[train], 'synth'); weight[k] *= 3        # lookalikes
weight /= weight.sum(); others = train[ty == OTHER]
sched = torch.optim.lr_scheduler.OneCycleLR(opt, 6e-3, total_steps=args.epochs * steps)


def evaluate(idx):
    net.eval(); out = []; m = (N - fe.SAMPLES) // 2
    with torch.no_grad():
        for i in range(0, len(idx), 512):
            x = X[idx[i:i + 512]].to(dev).float()[:, m:m + fe.SAMPLES]
            out.append(net(feats(x + torch.randn_like(x) * 10)).softmax(1))
    return torch.cat(out).cpu(), Y[idx]


test = np.where(S == 2)[0]; check = test if len(test) < 6000 else np.sort(rng.choice(test, 6000, replace=False))
print(f'{dev}, {len(classes)} classes, {sum(p.numel() for p in net.parameters())} parameters', flush=True)
for ep in range(args.epochs):
    net.train(); t = time.time(); perm = rng.choice(train, steps * bs, p=weight); total = 0.0
    for b in range(steps):
        i = np.sort(perm[b * bs:(b + 1) * bs])
        o = np.sort(rng.choice(others, bs))
        x, y = augment(X[i].to(dev).float(), Y[i].to(dev), length[i].to(dev), X[o].to(dev).float(), is_phrase[i].to(dev))
        f = feats(x[:, :fe.SAMPLES])
        for _ in range(2):      # SpecAugment
            a = int(rng.integers(0, fe.FRAMES - 7)); f[:, a:a + int(rng.integers(0, 7))] = 0
            a = int(rng.integers(0, 34)); f[:, :, a:a + int(rng.integers(0, 6))] = 0
        loss = F.cross_entropy(net(f), y, label_smoothing=0.05)
        opt.zero_grad(set_to_none=True); loss.backward(); opt.step(); sched.step(); total += loss.item()
    p, y = evaluate(check)
    print(f'epoch {ep + 1} loss {total / steps:.3f} val {(p.argmax(1) == y).float().mean():.4f} {time.time() - t:.0f}s', flush=True)
torch.save(net.state_dict(), args.ckpt)
p, y = evaluate(test); best = p.argmax(1); group = np.array([g if g in ('own', 'real') else 'ruslan' if 'ruslan' in g else 'multi' for g in src[test]])
for c, name in enumerate(classes[:OTHER]):
    line = [f'{g} {(best[k] == c).float().mean():.3f} of {len(k)}' for g in ('own', 'real', 'ruslan', 'multi') for k in [np.flatnonzero((y.numpy() == c) & (group == g))] if len(k)]
    k = y == OTHER; print(f'  {name:10s} ' + ', '.join(line) + f'; other words taken for it (p > 0.7): {int((p[k, c] > .7).sum())} of {int(k.sum())}')


# Export: batch norm folded into the convolutions, weights as [out][kernel][in].
def fold(c, b):
    g = b.weight / (b.running_var + b.eps).sqrt()
    return (c.weight * g[:, None, None]).permute(0, 2, 1).detach().cpu().numpy(), (b.bias - b.running_mean * g).detach().cpu().numpy()


layers = [('c0', *fold(net.c0, net.b0))]
for n, b in enumerate(net.blocks):
    layers += [(f'b{n}c1', *fold(b.c1, b.b1)), (f'b{n}c2', *fold(b.c2, b.b2)), (f'b{n}cs', *fold(b.cs, b.bs))]
arr = lambda a: ','.join(f'{v:.7g}f' if ('.' in f'{v:.7g}' or 'e' in f'{v:.7g}') else f'{v:.7g}.0f' for v in np.asarray(a).ravel())
def pack(name, w):
    # 16-bit weights: half the flash, same results.
    w = np.asarray(w).ravel(); scale = np.abs(w).max() / 32767
    return f'static const short {name}_w[] = {{{",".join(map(str, np.round(w / scale).astype(int)))}}};\nstatic const float {name}_s = {scale:.9g}f;\n'


with open(args.out, 'w', newline='\n') as f:
    f.write('/* Generated by tools/train.py from synthetic voices, the Multilingual\n * Spoken Words Corpus and Google Speech Commands (both CC BY 4.0). Do not edit. */\n#ifndef KWS_MODEL_H\n#define KWS_MODEL_H\n')
    f.write(f'#define KWS_CLASSES {len(classes)}\n#define KWS_FRAMES {fe.FRAMES}\n#define KWS_SAMPLES {fe.SAMPLES}\n')
    f.write('static const char *const kws_labels[KWS_CLASSES] = {' + ','.join(f'"{c}"' for c in classes) + '};\n')
    f.write('enum {' + ','.join('KW_' + c.strip('_').upper() for c in classes) + '};\n')
    f.write(f'static const float kws_window[{fe.WINDOW}] = {{{arr(fe.hann())}}};\n')
    m = fe.mel_matrix(); f.write(f'static const float kws_mel[{fe.MELS}][{fe.FFT // 2 + 1}] = {{{arr(m)}}};\n')
    f.write(f'static const short kws_mel_range[{fe.MELS}][2] = {{' + ','.join('{%d,%d}' % (np.nonzero(r)[0][0], np.nonzero(r)[0][-1] + 1) for r in m) + '};\n')
    for n, w, b in layers:
        f.write(pack(n, w) + f'static const float {n}_b[] = {{{arr(b)}}};\n')
    f.write(pack('fc', net.fc.weight.detach().cpu()) + f'static const float fc_b[] = {{{arr(net.fc.bias.detach().cpu())}}};\n#endif\n')
print('exported', args.out)
