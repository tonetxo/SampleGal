#include "voz_sampler.h"
#include <cmath>
#include <algorithm>

namespace samplegal {

VozSampler::VozSampler() = default;

void VozSampler::activar(int nota, float velocidade,
                          const float* datosMostra, size_t lonxitudeMostra,
                          int32_t frecuenciaMostra) {
    mFrecuenciaMostra = frecuenciaMostra;
    mVelocidade       = velocidade;
    mFrecuencia       = notaAFrecuencia(nota);
    mNotaActual       = nota;
    mDatosMostra      = datosMostra;
    mLonxitudeMostra  = lonxitudeMostra;
    mPosicion         = 0.0;
    mEnvelope         = 0.0f;

    // Calcular incremento de posición para pitch (ratio de resampling)
    // A mostra está gravada a frecuenciaMostra con nota base MIDI 60 (Do4, 261.63 Hz)
    static constexpr float kNotaBase = 60.0f;
    static constexpr float kFrecBase = 261.63f;
    mIncremento = static_cast<double>(mFrecuencia) / kFrecBase;

    // Activar bucle por defecto se hai mostra
    if (lonxitudeMostra > 0) {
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

void VozSampler::definirCrossfade(int32_t mostras) {
    mLonxitudeCrossfade = std::max(0, mostras);
}

void VozSampler::definirPosicionInicial(double posicion) {
    mPosicion = posicion;
}

// ── Lectura do buffer de mostra con resampling lineal e crossfade ────────────

float VozSampler::lerMostraBuffer() {
    if (!mDatosMostra || mLonxitudeMostra == 0) return 0.0f;

    // Función auxiliar: ler mostra interpolada nunha posición dada
    auto lerInterpolada = [this](double pos) -> float {
        size_t idx0 = static_cast<size_t>(pos);
        size_t idx1 = idx0 + 1;
        float frac  = static_cast<float>(pos - static_cast<double>(idx0));

        if (idx0 >= mLonxitudeMostra) idx0 = mLonxitudeMostra - 1;
        if (idx1 >= mLonxitudeMostra) idx1 = mLonxitudeMostra - 1;

        return mDatosMostra[idx0] + frac * (mDatosMostra[idx1] - mDatosMostra[idx0]);
    };

    float mostra = lerInterpolada(mPosicion);

    // ── Crossfade: mesturar coas mostras do inicio do bucle cando nos achegamos ao fin ──
    if (mBucleActivo && mLonxitudeCrossfade > 0) {
        double finBucle = static_cast<double>(mFinBucle);
        double inicioBucle = static_cast<double>(mInicioBucle);
        double inicioFade = finBucle - static_cast<double>(mLonxitudeCrossfade);

        if (mPosicion >= inicioFade && mPosicion < finBucle) {
            // Calcular factor de mestura (0.0 ao inicio do fade, 1.0 ao fin)
            double progreso = (mPosicion - inicioFade) / static_cast<double>(mLonxitudeCrossfade);
            float alpha = static_cast<float>(progreso);

            // Posición correspondente no inicio do bucle
            double posInicio = inicioBucle + (mPosicion - inicioFade);
            float mostraInicio = lerInterpolada(posInicio);

            // Mestura: fade out da mostra actual + fade in da mostra do inicio
            mostra = mostra * (1.0f - alpha) + mostraInicio * alpha;
        }
    }

    // Avanzar posición
    mPosicion += mIncremento;

    // Xestión do bucle
    if (mBucleActivo && mPosicion >= static_cast<double>(mFinBucle)) {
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
    if (!mDatosMostra || mLonxitudeMostra == 0) {
        // Sen mostra cargada → silencio
        if (mEstado != EstadoVoz::LIBRE) {
            mEstado = EstadoVoz::LIBRE;
        }
        return;
    }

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

        float mostra = lerMostraBuffer();
        float saida = mostra * mEnvelope * mVelocidade;

        // Saída estéreo (L e R iguais — mono)
        bufferSaida[i * 2]     += saida;
        bufferSaida[i * 2 + 1] += saida;
    }
}

// ── Conversión nota MIDI → Hz ─────────────────────────────────────────────────

float VozSampler::notaAFrecuencia(int nota) {
    return 440.0f * std::pow(2.0f, (nota - 69) / 12.0f);
}

} // namespace samplegal
