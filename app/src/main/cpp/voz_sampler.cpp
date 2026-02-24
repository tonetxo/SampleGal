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

    // Configurar timestretch se está activo
    if (mTimeStretchActivo) {
        mTimeStretch.configurar(frecuenciaMostra);
        // O RubberBand fará o pitch shift á pitch desexada (mIncremento)
        // mentres preserva o tempo orixinal (timeRatio=1.0 xa definido no envoltorio)
        mTimeStretch.definirRate(static_cast<float>(mIncremento));
        mTimeStretch.activar(true);
        mTsBufferEntrada.clear();
        mTsBufferSaida.clear();
        
        // Cando operamos con estiramiento profesional (RubberBand), xogamos ao revés:
        // A taxa de lectura de VozSampler debe ser orixinal (1.0), para darlle as
        // mostras puras orixinais respectando os bucles físicos, e deixamos que
        // RubberBand as remostre (pitch shift) asíncronamente nos seus bloques internos.
        mIncremento = 1.0; 
    } else {
        mTimeStretch.activar(false);
    }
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

void VozSampler::activarTimeStretch(bool activo) {
    mTimeStretchActivo = activo;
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
            // Progreso do fade de 0.0 (inicio do fade) a 1.0 (fin do bucle)
            double progreso = (mPosicion - inicioFade) / static_cast<double>(mLonxitudeCrossfade);
            float alpha = static_cast<float>(progreso);

            // A mostra do inicio do bucle debe avanzar ao mesmo ritmo que a reprodución actual
            double offsetFade = mPosicion - inicioFade;
            double posInicio = inicioBucle + offsetFade;
            
            // Protexer lectura fóra de límites se o inicio + offset supera o fin do bucle ou da mostra
            if (posInicio >= static_cast<double>(mFinBucle)) {
                posInicio = inicioBucle + std::fmod(posInicio - static_cast<double>(mFinBucle), 
                            static_cast<double>(mFinBucle - mInicioBucle));
            }

            float mostraInicio = lerInterpolada(posInicio);

            // Equal-power crossfade (coseno aproximado para mellor mantemento da enerxía)
            float gainOut = std::cos(alpha * M_PI * 0.5f);
            float gainIn  = std::sin(alpha * M_PI * 0.5f);
            mostra = mostra * gainOut + mostraInicio * gainIn;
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

    // ── Modo TimeStretch (pitch shift con preservación de duración grazas a RubberBand) ──────────
    if (mTimeStretchActivo && mTimeStretch.estaActivo()) {
        int32_t mostrasXeradas = 0;

        while (mostrasXeradas < numFotogramas) {
            int32_t dispoñibles = static_cast<int32_t>(mTsBufferSaida.size());
            int32_t necesarias = numFotogramas - mostrasXeradas;

            // Se non hai mostras dispoñibles na saída para o que nos falta, procesamos.
            if (dispoñibles < necesarias && mEstado != EstadoVoz::LIBRE) {
                int32_t requiridas = std::max(0, mTimeStretch.obterMostrasRequeridas());
                
                if (requiridas > 0) {
                    mTsBufferEntrada.resize(requiridas);

                    for (int32_t i = 0; i < requiridas; ++i) {
                        if (mEstado == EstadoVoz::LIBRE) {
                            mTsBufferEntrada[i] = 0.0f;
                            continue;
                        }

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
                                    for (int32_t j = i; j < requiridas; ++j)
                                        mTsBufferEntrada[j] = 0.0f;
                                    break; // Sae do switch ADSR
                                }
                                break;
                            default:
                                break;
                        }

                        float mostra = lerMostraBuffer();
                        mTsBufferEntrada[i] = mostra * mEnvelope * mVelocidade;
                    }

                    // Pasar o bloque de audio do sample ao buffer do motor RubberBand
                    mTimeStretch.procesar(mTsBufferEntrada.data(), requiridas, mTsBufferSaida, necesarias - dispoñibles);
                } else {
                    // Cando non nos requiren máis frames extraíbles directamente, recuperámolas sen entrar máis info.
                    mTimeStretch.procesar(nullptr, 0, mTsBufferSaida, necesarias - dispoñibles);
                }
            }

            // Se tras procesar non nos recadou frames recuperables suficientes para continuar o buffer.
            if (mTsBufferSaida.empty()) {
                if (mEstado == EstadoVoz::LIBRE) {
                     break; 
                }
                break;
            }

            // Transferir ao buffer estéreo de saída
            dispoñibles = static_cast<int32_t>(mTsBufferSaida.size());
            int32_t copiar = std::min(dispoñibles, numFotogramas - mostrasXeradas);

            for (int32_t i = 0; i < copiar; ++i) {
                int32_t idx = mostrasXeradas + i;
                bufferSaida[idx * 2]     += mTsBufferSaida[i];
                bufferSaida[idx * 2 + 1] += mTsBufferSaida[i];
            }

            mTsBufferSaida.erase(mTsBufferSaida.begin(), mTsBufferSaida.begin() + copiar);
            mostrasXeradas += copiar;
        }
        return;
    }

    // ── Modo clásico (resampling puro, sen preservación de duración) ──────────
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
