#include "gravacion.h"
#include <oboe/Oboe.h>
#include <android/log.h>
#include <algorithm>

#define LOG_TAG "Gravacion"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO,  LOG_TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)

namespace samplegal {

/// Clase interna que implementa o callback de entrada de Oboe
class CallbackEntrada : public oboe::AudioStreamDataCallback {
public:
    explicit CallbackEntrada(Gravacion& gravacion) : mGravacion(gravacion) {}

    oboe::DataCallbackResult onAudioReady(
            oboe::AudioStream* /*fluxo*/,
            void* audioData,
            int32_t numFotogramas) override {
        if (mGravacion.estado() == EstadoGravacion::GRAVANDO) {
            mGravacion.procesarFotogramas(
                reinterpret_cast<const float*>(audioData),
                numFotogramas
            );
        }
        return oboe::DataCallbackResult::Continue;
    }

private:
    Gravacion& mGravacion;
};

// ── Construtor / destrutor ────────────────────────────────────────────────────

Gravacion::Gravacion(size_t capacidadeMaximaFotogramas)
    : mCapacidadeMaxima(capacidadeMaximaFotogramas) {
    // Reservar capacidade para evitar realocacións durante a gravación
    mBuffer.reserve(mCapacidadeMaxima);
}

// ── Inicialización ────────────────────────────────────────────────────────────

bool Gravacion::inicializar(int32_t frecuenciaMostra) {
    mFrecuenciaMostra = frecuenciaMostra;

    auto* callbackPtr = new CallbackEntrada(*this);

    oboe::AudioStreamBuilder constructor;
    constructor.setDirection(oboe::Direction::Input)
               ->setPerformanceMode(oboe::PerformanceMode::LowLatency)
               ->setSharingMode(oboe::SharingMode::Exclusive)
               ->setFormat(oboe::AudioFormat::Float)
               ->setChannelCount(oboe::ChannelCount::Mono)
               ->setSampleRate(frecuenciaMostra)
               ->setDataCallback(callbackPtr);

    std::shared_ptr<oboe::AudioStream> fluxo;
    oboe::Result resultado = constructor.openStream(fluxo);
    if (resultado != oboe::Result::OK) {
        LOGE("Non se puido abrir o fluxo de entrada: %s", oboe::convertToText(resultado));
        delete callbackPtr;
        return false;
    }

    mFluxoEntrada = fluxo.get();
    // Nota: gardamos o callback de forma estática para este exemplo.
    // Nunha implementación completa usaríase RAII con punteiros propietarios.

    LOGI("Módulo de gravación inicializado: %d Hz mono", frecuenciaMostra);
    return true;
}

void Gravacion::liberar() {
    if (mFluxoEntrada) {
        auto* fluxo = reinterpret_cast<oboe::AudioStream*>(mFluxoEntrada);
        fluxo->stop();
        fluxo->close();
        mFluxoEntrada = nullptr;
    }
}

// ── Control de gravación ──────────────────────────────────────────────────────

void Gravacion::iniciar() {
    mEstado.store(EstadoGravacion::GRAVANDO);
    if (mFluxoEntrada) {
        reinterpret_cast<oboe::AudioStream*>(mFluxoEntrada)->start();
    }
    LOGI("Gravación iniciada");
}

void Gravacion::deter() {
    mEstado.store(EstadoGravacion::REMATADA);
    if (mFluxoEntrada) {
        reinterpret_cast<oboe::AudioStream*>(mFluxoEntrada)->stop();
    }
    mPosFinal = mBuffer.size();
    LOGI("Gravación rematada: %zu fotogramas capturados", mPosFinal);
}

void Gravacion::reiniciar() {
    mBuffer.clear();
    mPosFinal = 0;
    mEstado.store(EstadoGravacion::PREPARADA);
}

// ── Callback (hilo de audio) ──────────────────────────────────────────────────

void Gravacion::procesarFotogramas(const float* datos, int32_t numFotogramas) {
    // Evitar sobrepasar a capacidade máxima
    size_t espazoDispo = mCapacidadeMaxima - mBuffer.size();
    size_t copiar = std::min(static_cast<size_t>(numFotogramas), espazoDispo);

    if (copiar == 0) {
        // Buffer cheo — deter automaticamente
        deter();
        return;
    }

    mBuffer.insert(mBuffer.end(), datos, datos + copiar);
}

} // namespace samplegal
