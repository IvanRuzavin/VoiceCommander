/*
 * A small residual 1-D CNN (TC-ResNet style) in floating point. Data is stored
 * [time][channel] and weights [out][time][in], so every convolution output is
 * one dot product over contiguous memory, which the compiler maps onto the
 * Cortex-M85's Helium vector unit.
 */
#include "kws.h"
#include "kws_model.h"
#include <math.h>
#include <string.h>

#define WINDOW  480
#define FFT     512
#define MELS    40
#define FRAMES  KWS_FRAMES
#define PAD     4

static float history[WINDOW];
static float mel_ring[FRAMES][MELS];
static int mel_next;
static float cos_table[FFT / 2], sin_table[FFT / 2];
static float probs[KWS_CLASSES];

static void fft(float *re, float *im)
{
    for (unsigned i = 1, j = 0; i < FFT; ++i) {
        unsigned bit = FFT >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) {
            float t = re[i]; re[i] = re[j]; re[j] = t;
            t = im[i]; im[i] = im[j]; im[j] = t;
        }
    }
    for (unsigned len = 2; len <= FFT; len <<= 1) {
        unsigned half = len / 2, step = FFT / len;
        for (unsigned i = 0; i < FFT; i += len) {
            for (unsigned k = 0; k < half; ++k) {
                float c = cos_table[k * step], s = sin_table[k * step];
                float a = re[i + k + half], b = im[i + k + half];
                float x = a * c + b * s, y = b * c - a * s;
                re[i + k + half] = re[i + k] - x; im[i + k + half] = im[i + k] - y;
                re[i + k] += x; im[i + k] += y;
            }
        }
    }
}

void kws_reset(void)
{
    memset(history, 0, sizeof(history));
    for (int t = 0; t < FRAMES; ++t)
        for (int m = 0; m < MELS; ++m) mel_ring[t][m] = 0.0f;
    mel_next = 0;
}

void kws_feed(const float *hop)
{
    static float re[FFT], im[FFT], power[FFT / 2 + 1];
    if (cos_table[0] == 0.0f) {
        for (int i = 0; i < FFT / 2; ++i) {
            cos_table[i] = cosf(6.283185307f * (float)i / FFT);
            sin_table[i] = sinf(6.283185307f * (float)i / FFT);
        }
    }
    memmove(history, history + KWS_HOP, (WINDOW - KWS_HOP) * sizeof(float));
    memcpy(history + WINDOW - KWS_HOP, hop, KWS_HOP * sizeof(float));
    memset(im, 0, sizeof(im));
    memset(re, 0, sizeof(re));
    for (int i = 0; i < WINDOW; ++i) re[i] = history[i] * kws_window[i];
    fft(re, im);
    for (int i = 0; i <= FFT / 2; ++i) power[i] = re[i] * re[i] + im[i] * im[i];
    for (int m = 0; m < MELS; ++m) {
        float sum = 0.0f;
        for (int i = kws_mel_range[m][0]; i < kws_mel_range[m][1]; ++i) sum += power[i] * kws_mel[m][i];
        mel_ring[mel_next][m] = logf(sum / WINDOW + 1e-2f);
    }
    mel_next = (mel_next + 1) % FRAMES;
}

static float dot(const float *restrict a, const float *restrict b, int n)
{
    float sum = 0.0f;
    for (int i = 0; i < n; ++i) sum += a[i] * b[i];
    return sum;
}

/* The weights are stored as 16-bit integers with one scale per layer. */
typedef struct { const short *w; float scale; const float *bias; } layer_t;
#define LAYER(name) (&(const layer_t){ name##_w, name##_s, name##_b })

static const float *unpack(const layer_t *l, int from, int n)
{
    static float w[9 * 72];
    const short *restrict q = l->w + from;
    for (int i = 0; i < n; ++i) w[i] = (float)q[i] * l->scale;
    return w;
}

/* in has PAD zeroed frames before and after its frames; returns the output length. */
static int conv(const float *in, int frames, int ci, float *out, int co, int kernel, int stride, const layer_t *l)
{
    int count = (frames - 1) / stride + 1;
    for (int o = 0; o < co; ++o) {
        const float *w = unpack(l, o * kernel * ci, kernel * ci);
        for (int t = 0; t < count; ++t)
            out[t * co + o] = dot(in + (t * stride - kernel / 2) * ci, w, kernel * ci) + l->bias[o];
    }
    return count;
}

#define MAX_CH 72
static float buf_a[(FRAMES + 2 * PAD) * MAX_CH], buf_b[(FRAMES + 2 * PAD) * MAX_CH], buf_c[FRAMES * MAX_CH];

static void relu(float *x, int n) { for (int i = 0; i < n; ++i) x[i] = x[i] > 0.0f ? x[i] : 0.0f; }

static int block(int frames, int ci, int co, const layer_t *first, const layer_t *second, const layer_t *skip)
{
    int n = conv(buf_a + PAD * ci, frames, ci, buf_c, co, 1, 2, skip);
    memset(buf_b, 0, sizeof(buf_b));
    conv(buf_a + PAD * ci, frames, ci, buf_b + PAD * co, co, 9, 2, first);
    relu(buf_b + PAD * co, n * co);
    memset(buf_a, 0, sizeof(buf_a));
    conv(buf_b + PAD * co, n, co, buf_a + PAD * co, co, 9, 1, second);
    float *out = buf_a + PAD * co;
    for (int i = 0; i < n * co; ++i) out[i] += buf_c[i];
    relu(out, n * co);
    return n;
}

const float *kws_run(void)
{
    float mean = 0.0f;
    memset(buf_b, 0, sizeof(buf_b));
    float *in = buf_b + PAD * MELS;
    for (int t = 0; t < FRAMES; ++t) {
        const float *row = mel_ring[(mel_next + t) % FRAMES];
        for (int m = 0; m < MELS; ++m) { in[t * MELS + m] = row[m]; mean += row[m]; }
    }
    mean /= FRAMES * MELS;
    for (int i = 0; i < FRAMES * MELS; ++i) in[i] -= mean;

    memset(buf_a, 0, sizeof(buf_a));
    conv(in, FRAMES, MELS, buf_a + PAD * 24, 24, 3, 1, LAYER(c0));
    relu(buf_a + PAD * 24, FRAMES * 24);
    int n = block(FRAMES, 24, 36, LAYER(b0c1), LAYER(b0c2), LAYER(b0cs));
    n = block(n, 36, 48, LAYER(b1c1), LAYER(b1c2), LAYER(b1cs));
    n = block(n, 48, 72, LAYER(b2c1), LAYER(b2c2), LAYER(b2cs));

    float pooled[72] = { 0 }, top = -1e9f, total = 0.0f;
    const float *x = buf_a + PAD * 72;
    for (int t = 0; t < n; ++t) for (int c = 0; c < 72; ++c) pooled[c] += x[t * 72 + c];
    for (int c = 0; c < 72; ++c) pooled[c] /= (float)n;
    for (int k = 0; k < KWS_CLASSES; ++k) {
        probs[k] = dot(pooled, unpack(LAYER(fc), k * 72, 72), 72) + fc_b[k];
        if (probs[k] > top) top = probs[k];
    }
    for (int k = 0; k < KWS_CLASSES; ++k) total += probs[k] = expf(probs[k] - top);
    for (int k = 0; k < KWS_CLASSES; ++k) probs[k] /= total;
    return probs;
}
