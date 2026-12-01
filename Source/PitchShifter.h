#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <algorithm>
#include <cmath>
#include <vector>

// Pitch shifter de alta calidad: phase vocoder con "identity phase locking"
// (Laroche & Dolson, 1999). Cada pico espectral se traslada con toda su region
// de influencia, y su fase se acumula con la frecuencia instantanea * ratio, asi
// se conserva la coherencia de fase y se evita el sonido "metalico" / "phasey"
// del phase vocoder clasico.
//
// Costo: FFT de 4096 puntos con 87.5% de solapamiento (8x). Es pesado a proposito,
// la prioridad es la calidad. Latencia = tamano de FFT - 1 (~85 ms a 48 kHz),
// el plugin se la informa al host para que la compense.
namespace fcdrop
{
namespace tuning
{
    constexpr int   overlapFactor = 8;      // 8x = 87.5% de solapamiento (mejor calidad)
    constexpr int   fftOrderLow   = 12;     // 4096 puntos hasta 50 kHz
    constexpr int   fftOrderHigh  = 13;     // 8192 puntos para 88.2 kHz o mas
    constexpr float peakThreshold = 1.0e-3f; // un pico debe estar a menos de -60 dB del maximo
}

// ---------------------------------------------------------------------------
// FFT compleja radix-2 propia (la inversa ya divide por N)
class SimpleFFT
{
public:
    void prepare (int order)
    {
        n = 1 << order;
        rev.assign ((size_t) n, 0);
        for (int i = 1; i < n; ++i)
            rev[(size_t) i] = (rev[(size_t) (i >> 1)] >> 1) | ((i & 1) << (order - 1));

        cosT.resize ((size_t) n / 2);
        sinT.resize ((size_t) n / 2);
        for (int k = 0; k < n / 2; ++k)
        {
            const double a = 2.0 * juce::MathConstants<double>::pi * k / n;
            cosT[(size_t) k] = (float) std::cos (a);
            sinT[(size_t) k] = (float) std::sin (a);
        }
    }

    void transform (float* re, float* im, bool inverse) const
    {
        for (int i = 0; i < n; ++i)
        {
            const int j = rev[(size_t) i];
            if (j > i) { std::swap (re[i], re[j]); std::swap (im[i], im[j]); }
        }

        for (int len = 2; len <= n; len <<= 1)
        {
            const int half = len >> 1, step = n / len;
            for (int i = 0; i < n; i += len)
            {
                for (int k = 0; k < half; ++k)
                {
                    const float wr = cosT[(size_t) (k * step)];
                    const float wi = inverse ? sinT[(size_t) (k * step)] : -sinT[(size_t) (k * step)];
                    const int a = i + k, b = a + half;
                    const float tr = re[b] * wr - im[b] * wi;
                    const float ti = re[b] * wi + im[b] * wr;
                    re[b] = re[a] - tr;  im[b] = im[a] - ti;
                    re[a] += tr;         im[a] += ti;
                }
            }
        }

        if (inverse)
        {
            const float s = 1.0f / (float) n;
            for (int i = 0; i < n; ++i) { re[i] *= s; im[i] *= s; }
        }
    }

private:
    int n = 0;
    std::vector<int>   rev;
    std::vector<float> cosT, sinT;
};

// ---------------------------------------------------------------------------
class PitchShifter
{
public:
    void prepare (double sampleRate)
    {
        order = sampleRate > 50000.0 ? tuning::fftOrderHigh : tuning::fftOrderLow;
        N     = 1 << order;
        half  = N / 2;
        mask  = N - 1;
        H     = N / tuning::overlapFactor;
        fft.prepare (order);

        window.assign ((size_t) N, 0.0f);
        double sumSq = 0.0;
        for (int i = 0; i < N; ++i)
        {
            const double w = 0.5 - 0.5 * std::cos (2.0 * juce::MathConstants<double>::pi * i / N);
            window[(size_t) i] = (float) w;
            sumSq += w * w;
        }
        outScale = (float) ((double) H / sumSq);   // normaliza el overlap-add (Hann analisis + Hann sintesis)

        inRing.assign  ((size_t) N, 0.0f);
        outRing.assign ((size_t) N, 0.0f);
        re.assign ((size_t) N, 0.0f);
        im.assign ((size_t) N, 0.0f);

        const size_t bins = (size_t) half + 1;
        mag.assign (bins, 0.0f);      phase.assign (bins, 0.0f);
        anaPrev.assign (bins, 0.0f);  synPrev.assign (bins, 0.0f);
        outMag.assign (bins, 0.0f);   outPhase.assign (bins, 0.0f);
        peaks.clear();
        peaks.reserve (bins);

        wr = rd = hopCount = 0;
    }

    int getLatency() const noexcept { return N - 1; }
    void setRatio (float r) noexcept { ratio = r; }

    // wet = senal con pitch cambiado; dryDelayed = entrada retrasada la misma latencia
    // (sirve para mezclar OCT DRY y para el bypass sin saltos de fase)
    void process (float in, float& wet, float& dryDelayed)
    {
        inRing[(size_t) wr] = in;
        wr = (wr + 1) & mask;
        dryDelayed = inRing[(size_t) wr];          // la muestra mas vieja = entrada retrasada N-1

        if (++hopCount >= H)
        {
            hopCount = 0;
            processFrame();
        }

        wet = outRing[(size_t) rd];
        outRing[(size_t) rd] = 0.0f;
        rd = (rd + 1) & mask;
    }

private:
    static constexpr float twoPi = juce::MathConstants<float>::twoPi;

    static float wrapPi (float x) { return x - twoPi * std::floor (x / twoPi + 0.5f); }

    int valleyBetween (int a, int b) const
    {
        int v = a + 1;
        for (int k = a + 1; k < b; ++k)
            if (mag[(size_t) k] < mag[(size_t) v]) v = k;
        return v;
    }

    void processFrame()
    {
        // Ventana + fftshift (el centro de la ventana queda en el indice 0 => fase cero)
        for (int i = 0; i < N; ++i)
        {
            re[(size_t) ((i + half) & mask)] = inRing[(size_t) ((wr + i) & mask)] * window[(size_t) i];
            im[(size_t) ((i + half) & mask)] = 0.0f;
        }

        fft.transform (re.data(), im.data(), false);

        float maxMag = 0.0f;
        for (int k = 0; k <= half; ++k)
        {
            const float r = re[(size_t) k], m = im[(size_t) k];
            mag[(size_t) k]   = std::sqrt (r * r + m * m);
            phase[(size_t) k] = std::atan2 (m, r);
            maxMag = std::max (maxMag, mag[(size_t) k]);
        }

        std::fill (outMag.begin(), outMag.end(), 0.0f);
        std::copy (synPrev.begin(), synPrev.end(), outPhase.begin());

        if (maxMag > 1.0e-9f)
        {
            // 1) picos espectrales
            peaks.clear();
            const float thr = maxMag * tuning::peakThreshold;
            for (int k = 2; k < half - 1; ++k)
            {
                const float m = mag[(size_t) k];
                if (m > thr && m > mag[(size_t) k - 1] && m >= mag[(size_t) k + 1]
                            && m > mag[(size_t) k - 2] && m >= mag[(size_t) k + 2])
                    peaks.push_back (k);
            }

            // 2) cada pico se traslada con su region de influencia (valle a valle)
            const int np = (int) peaks.size();
            for (int p = 0; p < np; ++p)
            {
                const int k  = peaks[(size_t) p];
                const int lo = p > 0      ? valleyBetween (peaks[(size_t) p - 1], k) + 1 : 0;
                const int hi = p < np - 1 ? valleyBetween (k, peaks[(size_t) p + 1])     : half;

                const int kt = (int) std::lround ((double) k * (double) ratio);
                if (kt < 0 || kt > half)
                    continue;

                // frecuencia instantanea del pico (avance de fase por salto)
                const float expected = twoPi * (float) k * (float) H / (float) N;
                const float dev      = wrapPi (phase[(size_t) k] - anaPrev[(size_t) k] - expected);
                const float advance  = expected + dev;

                // fase de sintesis del pico trasladado: acumula ratio * avance
                const float psi   = synPrev[(size_t) kt] + ratio * advance;
                const float theta = psi - phase[(size_t) k];
                const int   shift = kt - k;

                for (int j = lo; j <= hi; ++j)
                {
                    const int jt = j + shift;
                    if (jt < 0 || jt > half) continue;
                    if (mag[(size_t) j] > outMag[(size_t) jt])
                    {
                        outMag[(size_t) jt]   = mag[(size_t) j];
                        outPhase[(size_t) jt] = phase[(size_t) j] + theta;
                    }
                }
            }
        }

        std::copy (phase.begin(), phase.end(), anaPrev.begin());

        // 3) espectro de salida
        for (int k = 0; k <= half; ++k)
        {
            const float p = wrapPi (outPhase[(size_t) k]);
            synPrev[(size_t) k] = p;
            re[(size_t) k] = outMag[(size_t) k] * std::cos (p);
            im[(size_t) k] = outMag[(size_t) k] * std::sin (p);
        }
        im[0] = 0.0f;
        im[(size_t) half] = 0.0f;
        for (int k = 1; k < half; ++k)
        {
            re[(size_t) (N - k)] =  re[(size_t) k];
            im[(size_t) (N - k)] = -im[(size_t) k];
        }

        fft.transform (re.data(), im.data(), true);

        // 4) ventana de sintesis + overlap-add
        for (int i = 0; i < N; ++i)
            outRing[(size_t) ((rd + i) & mask)] += re[(size_t) ((i + half) & mask)] * window[(size_t) i] * outScale;
    }

    SimpleFFT fft;
    int order = 12, N = 4096, half = 2048, mask = 4095, H = 512;
    int wr = 0, rd = 0, hopCount = 0;
    float ratio = 1.0f, outScale = 1.0f;

    std::vector<float> window, inRing, outRing, re, im;
    std::vector<float> mag, phase, anaPrev, synPrev, outMag, outPhase;
    std::vector<int>   peaks;
};

} // namespace fcdrop
