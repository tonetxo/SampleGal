#include "voz_sampler.h"
#include <cmath>
#include <algorithm>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

namespace samplegal {

VozSampler::VozSampler() = default;

void VozSampler::activar(int nota, float velocidade,
                          const float* datosMostra, size_t lonxitudeMostra,
                          int32_t frecuenciaMostra,
                          FormaOnda forma) {
    mFrecuenciaMostra = frecuenciaMostra;
    mForma            = forma;
    mVelocidade       = velocidade;
    mFrecuencia       = notaAFrecuencia(nota);
    mDatosMostra      = datosMostra;
    mLonxitudeMostra  = lonxitudeMostra;
    mPosicion         = 0.0;
    mFaseOnda         = 0.0;
    mEnvelope         = 0.0f;

    // Calcular incremento de posición para pitch (ratio de resampling)
    // A mostra está gravada a frecuenciaMostra con nota base MIDI 60 (Do4, 261.63 Hz)
    static constexpr float kNotaBase    = 60.0f;
    static constexpr float kFrecBase    = 261.63f;
    mIncremento = static_cast<double>(mFrecuencia) / kFrecBase;

    // Activar bucle por defecto se hai mostra
    if (mForma == FormaOnda::MOSTRA && lonxitudeMostra > 0) {
        mInicioBucle = static_cast<size_t>(lonxitudeMostra * 0.1);
        mFinBucle    = static_cast<size_t>(lonxitudeMostra * 0.9);
        mBucleActivo = true;
    } else {
        mBucleActivo = false;
    }

    mEstado = EstadoVoz::ATACANDO;
}

void VozSampler::liberarNota() {
    if (mEstado == EstadoVoz::ATACANDO || mEstado == EstadoVoz::MANTEMENTO) {
        mEstado = EstadoVoz::LIBERANDO;
    }
}

bool VozSampler::estaActiva() const {
    return mEstado != EstadoVoz::LIBRE;
}

void VozSampler::definirPuntosBucle(size_t inicio, size_t fin) {
    mInicioBucle = inicio;
    mFinBucle    = std::min(fin, mLonxitudeMostra > 0 ? mLonxitudeMostra - 1 : 0);
    mBucleActivo = (inicio < mFinBucle);
}

void VozSampler::desactivarBucle() {
    mBucleActivo = false;
}

// ── Xeración de formas de onda (modo sintetizador) ────────────────────────────

float VozSampler::xerarMostraSintetizador() {
    const double incrementoFase = mFrecuencia / static_cast<double>(mFrecuenciaMostra);
    float mostra = 0.0f;

    switch (mForma) {
        case FormaOnda::SERRA:
            mostra = static_cast<float>(2.0 * mFaseOnda - 1.0);
            break;
        case FormaOnda::CADRADA:
            mostra = (mFaseOnda < 0.5) ? 1.0f : -1.0f;
            break;
        case FormaOnda::TRIANGULO:
            mostra = static_cast<float>(
                mFaseOnda < 0.5
                    ? 4.0 * mFaseOnda - 1.0
                    : 3.0 - 4.0 * mFaseOnda
            );
            break;
        case FormaOnda::SENO:
            mostra = static_cast<float>(std::sin(2.0 * M_PI * mFaseOnda));
            break;
        default:
            mostra = 0.0f;
    }

    mFaseOnda += incrementoFase;
    if (mFaseOnda >= 1.0) mFaseOnda -= 1.0;

    return mostra;
}

// ── Lectura do buffer de mostra con resampling lineal ────────────────────────

float VozSampler::lerMostraBuffer() {
    if (!mDatosMostra || mLonxitudeMostra == 0) return 0.0f;

    // Interpolación lineal entre dúas mostras consecutivas
    size_t idx0 = static_cast<size_t>(mPosicion);
    size_t idx1 = idx0 + 1;
    float  frac = static_cast<float>(mPosicion - static_cast<double>(idx0));

    if (idx1 >= mLonxitudeMostra) {
        idx1 = mLonxitudeMostra - 1;
    }

    float m0 = mDatosMostra[idx0];
    float m1 = mDatosMostra[idx1];
    float mostra = m0 + frac * (m1 - m0);

    // Avanzar posición
    mPosicion += mIncremento;

    // Xestión do bucle con crossfade
    if (mBucleActivo && mPosicion >= static_cast<double>(mFinBucle)) {
        // Cruzar de volta ao inicio do bucle (crossfade simplificado)
        double sobrante = mPosicion - static_cast<double>(mFinBucle);
        mPosicion = static_cast<double>(mInicioBucle) + sobrante;
    } else if (mPosicion >= static_cast<double>(mLonxitudeMostra)) {
        // Fin da mostra sen bucle → inicia liberación
        liberarNota();
        mPosicion = static_cast<double>(mLonxitudeMostra - 1);
    }

    return mostra;
}

// ── Render: xera fotogramas estéreo sumados no buffer de saída ────────────────

void VozSampler::render(float* bufferSaida, int32_t numFotogramas) {
    for (int32_t i = 0; i < numFotogramas; ++i) {
        if (mEstado == EstadoVoz::LIBRE) break;

        // ADSR envelope
        switch (mEstado) {
            case EstadoVoz::ATACANDO:
                mEnvelope += kAtaque;
                if (mEnvelope >= 1.0f) {
                    mEnvelope = 1.0f;
                    mEstado   = EstadoVoz::MANTEMENTO;
                }
                break;
            case EstadoVoz::MANTEMENTO:
                // Mantén o envelope a 1.0
                break;
            case EstadoVoz::LIBERANDO:
                mEnvelope -= kRelease;
                if (mEnvelope <= 0.0f) {
                    mEnvelope = 0.0f;
                    mEstado   = EstadoVoz::LIBRE;
                    return;
                }
                break;
            default:
                break;
        }

        // Xerar mostra
        float mostra;
        if (mForma == FormaOnda::MOSTRA && mDatosMostra) {
            mostra = lerMostraBuffer();
        } else {
            mostra = xerarMostraSintetizador();
        }

        float saida = mostra * mEnvelope * mVelocidade;

        // Saída estéreo (L e R iguais — mono)
        bufferSaida[i * 2]     += saida;
        bufferSaida[i * 2 + 1] += saida;
    }
}

// ── Conversión nota MIDI → Hz ─────────────────────────────────────────────────

float VozSampler::notaAFrecuencia(int nota) {
    // A440: La4 = MIDI 69
    return 440.0f * std::pow(2.0f, (nota - 69) / 12.0f);
}

} // namespace samplegal
