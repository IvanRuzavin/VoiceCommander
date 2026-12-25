"""Log-mel front end shared by training and the firmware export (src/kws.c computes the same)."""
import numpy as np

RATE, WINDOW, HOP, FFT, MELS, FRAMES = 16000, 480, 320, 512, 40, 65
SAMPLES = WINDOW + HOP * (FRAMES - 1)      # 20960: 1.31 s
LOG_FLOOR = 1e-2                           # on int16-scaled power, far below the mic noise


def hann():
    return (0.5 - 0.5 * np.cos(2 * np.pi * np.arange(WINDOW) / WINDOW)).astype(np.float32)


def mel_matrix(low=100.0, high=7600.0):
    mel = lambda f: 1127.0 * np.log1p(f / 700.0)
    edges = 700.0 * np.expm1(np.linspace(mel(low), mel(high), MELS + 2) / 1127.0)
    bins = np.arange(FFT // 2 + 1) * RATE / FFT
    m = np.zeros((MELS, FFT // 2 + 1), np.float32)
    for i in range(MELS):
        a, b, c = edges[i:i + 3]
        m[i] = np.maximum(0, np.minimum((bins - a) / (b - a), (c - bins) / (c - b)))
        if m[i].sum() < 1e-3:              # filter narrower than one bin
            m[i, int(round(b * FFT / RATE))] = 1.0
    return m


def log_mel(pcm):
    """pcm: int16-scaled float array of SAMPLES -> [FRAMES, MELS], window mean removed."""
    idx = np.arange(WINDOW)[None] + HOP * np.arange(FRAMES)[:, None]
    spec = np.fft.rfft(pcm[idx] * hann(), FFT)
    out = np.log((np.abs(spec) ** 2) @ mel_matrix().T / WINDOW + LOG_FLOOR)
    return (out - out.mean()).astype(np.float32)
