#pragma once
#include <vector>
#include <cmath>
#include <algorithm>

namespace samplegal {

/**
 * Delay lixeiro con feedback e mix.
 */
class Delay {
public:
    Delay(int32_t maxDelayMostras) {
        mBuffer.resize(maxDelayMostras, 0.0f);
    }

    void configurar(int32_t tempoMostras, float feedback, float mix) {
        mTempoObxectivo = std::clamp(tempoMostras, 1, static_cast<int32_t>(mBuffer.size() - 1));
        if (mTempoActual == 0) mTempoActual = mTempoObxectivo;
        mFeedback = std::clamp(feedback, 0.0f, 0.95f);
        mMix = std::clamp(mix, 0.0f, 1.0f);
    }

    float procesar(float entrada) {
        // Suavizado suave do tempo de delay para evitar clics ao cambiar o bucle
        mTempoActual = mTempoActual * 0.999f + static_cast<float>(mTempoObxectivo) * 0.001f;
        
        int32_t tempo = static_cast<int32_t>(mTempoActual);
        int32_t lerIdx = (mEscribirIdx - tempo + static_cast<int32_t>(mBuffer.size())) % mBuffer.size();
        
        float atrasada = mBuffer[lerIdx];
        mBuffer[mEscribirIdx] = entrada + atrasada * mFeedback;
        
        mEscribirIdx = (mEscribirIdx + 1) % mBuffer.size();
        
        return entrada * (1.0f - mMix) + atrasada * mMix;
    }

    void reiniciar() {
        std::fill(mBuffer.begin(), mBuffer.end(), 0.0f);
    }

private:
    std::vector<float> mBuffer;
    int32_t mEscribirIdx{0};
    int32_t mTempoObxectivo{4800}; // 100ms por defecto
    float mTempoActual{0.0f};
    float mFeedback{0.5f};
    float mMix{0.3f};
};

/**
 * Reverb ultra-simple baseada nunha rede de peites (Comb filters) 
 * e filtros pasa-todo (All-pass). Estilo Schroeder/Freeverb minimalista.
 */
class Reverb {
public:
    Reverb() {
        // Tiempos de delay para 4 comb filters (en mostras a 48kHz)
        // Valores primos para evitar resonancias metálicas
        mCombDelays = {1116, 1188, 1277, 1356};
        mCombBuffers.resize(mCombDelays.size());
        for (size_t i = 0; i < mCombDelays.size(); ++i) {
            mCombBuffers[i].resize(mCombDelays[i], 0.0f);
        }
        
        // All-pass filters para densidade
        mApDelays = {225, 556, 441};
        mApBuffers.resize(mApDelays.size());
        for (size_t i = 0; i < mApDelays.size(); ++i) {
            mApBuffers[i].resize(mApDelays[i], 0.0f);
        }
    }

    void configurar(float mix, float roomSize) {
        mMix = std::clamp(mix, 0.0f, 1.0f);
        mRoomSize = std::clamp(roomSize, 0.1f, 0.98f);
    }

    float procesar(float entrada) {
        float out = 0.0f;
        
        // 4 Comb filters en paralelo
        for (size_t i = 0; i < mCombDelays.size(); ++i) {
            int32_t lerIdx = (mCombIndices[i] + 1) % mCombDelays[i];
            float atrasada = mCombBuffers[i][lerIdx];
            mCombBuffers[i][mCombIndices[i]] = entrada + atrasada * mRoomSize;
            mCombIndices[i] = lerIdx;
            out += atrasada;
        }
        
        out *= 0.25f; // Normalizar suma de combs
        
        // 3 All-pass filters en serie
        for (size_t i = 0; i < mApDelays.size(); ++i) {
            int32_t lerIdx = (mApIndices[i] + 1) % mApDelays[i];
            float atrasada = mApBuffers[i][lerIdx];
            float feedforward = out - atrasada * 0.5f;
            mApBuffers[i][mApIndices[i]] = feedforward;
            out = atrasada + feedforward * 0.5f;
            mApIndices[i] = lerIdx;
        }
        
        return entrada * (1.0f - mMix) + out * mMix;
    }

    void reiniciar() {
        for (auto& b : mCombBuffers) std::fill(b.begin(), b.end(), 0.0f);
        for (auto& b : mApBuffers) std::fill(b.begin(), b.end(), 0.0f);
    }

private:
    std::vector<int32_t> mCombDelays;
    std::vector<std::vector<float>> mCombBuffers;
    std::vector<int32_t> mCombIndices{0, 0, 0, 0};
    
    std::vector<int32_t> mApDelays;
    std::vector<std::vector<float>> mApBuffers;
    std::vector<int32_t> mApIndices{0, 0, 0};
    
    float mRoomSize{0.8f};
    float mMix{0.3f};
};

} // namespace samplegal
