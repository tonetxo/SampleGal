#include "timestretch.h"
#include <cmath>
#include <algorithm>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

namespace samplegal {

TimeStretch::TimeStretch() {
    xerarVenta();
}

void TimeStretch::configurar(int32_t frecuenciaMostra) {
    mFrecuenciaMostra = frecuenciaMostra;
    reiniciar();
}

void TimeStretch::definirRate(float rate) {
    mRate = std::clamp(rate, 0.25f, 4.0f);
}

void TimeStretch::activar(bool activo) {
    mActivo = activo;
    if (activo) {
        reiniciar();
    }
}

void TimeStretch::reiniciar() {
    mBufferEntrada.clear();
    mBufferSaida.clear();
    mPosicionAnalise  = 0.0;
    mPosicionSintese  = 0;
    mMostrasEmitidas  = 0;
}

// ── Ventá de Hann ─────────────────────────────────────────────────────────────

void TimeStretch::xerarVenta() {
    mVenta.resize(kTamanoVenta);
    for (int i = 0; i < kTamanoVenta; ++i) {
        // Ventá de von Hann
        mVenta[i] = 0.5f * (1.0f - std::cos(2.0f * static_cast<float>(M_PI) *
                    static_cast<float>(i) / static_cast<float>(kTamanoVenta - 1)));
    }
}

// ── Correlación cruzada normalizada ───────────────────────────────────────────

int TimeStretch::buscarMellorDesprazamento(const float* referencia, int lonRef,
                                            const float* candidata, int lonCand) const {
    int mellorDesp = 0;
    float mellorCorr = -1e30f;

    // Limitar o rango de busca ao dispoñible
    int maxDesp = std::min(kRangoBusca, lonCand - lonRef);
    if (maxDesp < 0) return 0;

    for (int d = 0; d <= maxDesp; ++d) {
        float corr = 0.0f;
        float enerxia1 = 0.0f;
        float enerxia2 = 0.0f;

        int lonComparar = std::min(lonRef, lonCand - d);
        for (int i = 0; i < lonComparar; ++i) {
            corr     += referencia[i] * candidata[i + d];
            enerxia1 += referencia[i] * referencia[i];
            enerxia2 += candidata[i + d] * candidata[i + d];
        }

        // Normalización para evitar sesgo por amplitude
        float denom = std::sqrt(enerxia1 * enerxia2);
        if (denom > 1e-8f) {
            corr /= denom;
        } else {
            corr = 0.0f;
        }

        if (corr > mellorCorr) {
            mellorCorr = corr;
            mellorDesp = d;
        }
    }

    return mellorDesp;
}

// ── Procesamento WSOLA ────────────────────────────────────────────────────────
//
// Enfoque con hop de síntese fixo:
//  - hopSintese = kHopSintese (constante, garante 50% overlap na saída)
//  - hopAnalise = hopSintese / rate (variable, controla o estiramiento)
//
// Isto asegura que as ventás Hann na saída sempre se solapan ao 50%,
// e a suma Hann(i) + Hann(i + hopSintese) ≈ 1.0 → sen distorsión de amplitude.

void TimeStretch::procesar(const float* entrada, int32_t numMostras,
                           std::vector<float>& saida) {
    if (!mActivo || numMostras <= 0) {
        // Bypass: copiar directamente
        size_t inicio = saida.size();
        saida.resize(inicio + numMostras);
        std::copy(entrada, entrada + numMostras, saida.data() + inicio);
        return;
    }

    // Acumular entrada no buffer interno
    mBufferEntrada.insert(mBufferEntrada.end(), entrada, entrada + numMostras);

    // Hop de análise (variable) e síntese (fixo)
    double hopAnalise = static_cast<double>(kHopSintese) / static_cast<double>(mRate);

    // Procesar mentres teñamos unha ventá completa + marxe de busca dispoñible na entrada
    while (static_cast<int>(mPosicionAnalise) + kTamanoVenta + kRangoBusca * 2
           < static_cast<int>(mBufferEntrada.size())) {

        int baseAnalise = static_cast<int>(mPosicionAnalise);

        // Asegurar espazo no buffer de saída
        int tamanoNecesario = mPosicionSintese + kTamanoVenta;
        if (static_cast<int>(mBufferSaida.size()) < tamanoNecesario) {
            mBufferSaida.resize(tamanoNecesario, 0.0f);
        }

        // Buscar mellor aliñamento por correlación cruzada (WSOLA)
        int desprazamento = 0;
        
        // Só buscamos aliñamento se xa emitimos polo menos unha ventá
        if (mPosicionSintese >= kHopSintese) {
            // A "referencia ideal" para o solapamento perfecto é o que xa escribimos na saída
            // A parte anterior da xanela na saída (o segundo solapamento da venta anterior)
            // é o que queremos que coincida coa primeira parte da nova xanela de entrada.
            
            // Calculamos as posicións de busca arredor da posición de análise base
            int posBuscaInicio = baseAnalise - kRangoBusca;
            if (posBuscaInicio < 0) posBuscaInicio = 0;
            
            // Restrinximos que o final da busca non saia do buffer
            int limiteMaximo = static_cast<int>(mBufferEntrada.size()) - kTamanoVenta;
            if (limiteMaximo < 0) break;
            
            int mellorDesp = 0;
            float maxCorr = -1e30f;
            
            // A nosa referencia para comparar é a metade derereita do que acabamos de meter na saída
            // (que corresponde coa primeira metade da nova xanela)
            int posReferenciaSaida = mPosicionSintese; 
            if (posReferenciaSaida + kHopSintese <= static_cast<int>(mBufferSaida.size())) {
                
                // Buscar no rango [-kRangoBusca, +kRangoBusca]
                int lonBusca = std::min(kRangoBusca * 2, limiteMaximo - posBuscaInicio);
                for (int d = 0; d <= lonBusca; ++d) {
                    int posCandidata = posBuscaInicio + d;
                    
                    float corr = 0.0f;
                    float enerxiaV = 0.0f;
                    float enerxiaR = 0.0f;
                    
                    // Comparamos só a área de solapamento (kHopSintese mostras)
                    for (int i = 0; i < kHopSintese; ++i) {
                        float r = mBufferSaida[posReferenciaSaida + i];
                        float v = mBufferEntrada[posCandidata + i] * mVenta[i]; // pre-aplicar a ventá de entrada no inicio
                        
                        corr += r * v;
                        enerxiaR += r * r;
                        enerxiaV += v * v;
                    }
                    
                    float denom = std::sqrt(enerxiaR * enerxiaV);
                    if (denom > 1e-8f) corr /= denom;
                    
                    if (corr > maxCorr) {
                        maxCorr = corr;
                        mellorDesp = posCandidata - baseAnalise;
                    }
                }
                desprazamento = mellorDesp;
            }
        }

        // A posición final de onde colleita a mostra de entrada
        int posAxustada = baseAnalise + desprazamento;
        
        posAxustada = std::max(0, posAxustada);
        if (posAxustada + kTamanoVenta > static_cast<int>(mBufferEntrada.size())) {
            posAxustada = static_cast<int>(mBufferEntrada.size()) - kTamanoVenta;
        }

        // Overlap-add con ventá de Hann (a suma de 2 ventás desprazadas 50% é 1.0)
        for (int i = 0; i < kTamanoVenta; ++i) {
            int idx = mPosicionSintese + i;
            mBufferSaida[idx] += mBufferEntrada[posAxustada + i] * mVenta[i];
        }

        // Avanzar posicións
        mPosicionAnalise += hopAnalise;
        mPosicionSintese += kHopSintese;
    }

    // Emitir mostras listas (solapamento completo)
    int mostrasListas = mPosicionSintese - kHopSintese;
    if (mostrasListas > mMostrasEmitidas && mostrasListas > 0) {
        int emitir = mostrasListas - mMostrasEmitidas;
        size_t inicio = saida.size();
        saida.resize(inicio + emitir);

        for (int i = 0; i < emitir; ++i) {
            saida[inicio + i] = mBufferSaida[mMostrasEmitidas + i];
        }
        mMostrasEmitidas = mostrasListas;
    }

    // Compactar buffers periodicamente
    int compactar = std::min(mMostrasEmitidas, mPosicionSintese);
    if (compactar > 8192) {
        int eliminar = compactar - kHopSintese;
        if (eliminar > 0) {
            mBufferSaida.erase(mBufferSaida.begin(), mBufferSaida.begin() + eliminar);
            mPosicionSintese -= eliminar;
            mMostrasEmitidas -= eliminar;
        }
    }

    // Compactar buffer de entrada
    int consumida = static_cast<int>(mPosicionAnalise);
    int marxe = kTamanoVenta + kHopSintese; // Manter pasado para correlación
    int eliminarEntrada = consumida - marxe;
    if (eliminarEntrada > 0 && eliminarEntrada < static_cast<int>(mBufferEntrada.size())) {
        mBufferEntrada.erase(mBufferEntrada.begin(), mBufferEntrada.begin() + eliminarEntrada);
        mPosicionAnalise -= eliminarEntrada;
    }
}

} // namespace samplegal
