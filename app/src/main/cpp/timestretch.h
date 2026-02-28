#pragma once
#include <cstdint>
#include <memory>
#include <vector>

// Declaración anticipada para non expoñer cabaceiras de RubberBand no header
// público
namespace RubberBand {
class RubberBandStretcher;
}

namespace samplegal {

/**
 * TimeStretch: Wrap do procesador profesional RubberBand (R2 / Faster engine).
 *
 * Permite estirar ou comprimir audio no dominio temporal sen alterar o pitch,
 * conservando os transitorios e con bloqueo de fase de calidade profesional.
 *
 * IMPORTANTE: En modo real-time, RubberBand require:
 * 1. Alimentar getPreferredStartPad() mostras de silencio ao inicio
 * 2. Descartar getStartDelay() mostras da saída (latencia interna)
 *
 * NOTA: Todos os métodos escriben nun buffer proporcionado polo chamador
 * (punteiro + capacidade) para evitar calquera alocación de memoria no fío de
 * audio.
 */
class TimeStretch {
public:
  TimeStretch();
  ~TimeStretch();

  /// Inicializa a instancia de RubberBand (ou reconfiguraina se cambia a
  /// frecuencia)
  void configurar(int32_t frecuenciaMostra);

  /// Define o factor de pitch shift/time stretch.
  void definirRate(float rate);

  /// Activa ou desactiva o procesamento
  void activar(bool activo);

  /// Limpa buffers e reinicia a fase do stretcher (ideal ao disparar nova
  /// nota). Tamén alimenta o padding inicial e configura o descarte de
  /// latencia.
  void reiniciar();

  /// Indica se o procesador está activo
  bool estaActivo() const { return mActivo; }

  /// Devolve o número de mostras que require o stretcher neste momento
  int32_t obterMostrasRequeridas() const;

  /// Devolve cantas mostras procesadas están dispoñibles para recuperar
  int32_t disponibles() const;

  /**
   * Procesa un bloque de mostras mono mediante RubberBand.
   * Escribe as mostras producidas no buffer fornecido polo chamador.
   *
   * @param entrada            Punteiro ás mostras orixinais
   * @param numMostrasEntrada  Cantas mostras se lle pasan a procesar
   * @param bufferSaida        Buffer pre-alocado do chamador onde se escriben
   *                           as mostras producidas
   * @param capacidadeSaida    Número máximo de mostras que caben no buffer
   * @return                   Número de mostras efectivamente escritas en
   *                           bufferSaida
   */
  int32_t procesar(const float *entrada, int32_t numMostrasEntrada,
                   float *bufferSaida, int32_t capacidadeSaida);

  /**
   * Recupera mostras xa procesadas sen alimentar novas entradas.
   *
   * @param bufferSaida   Buffer pre-alocado do chamador
   * @param maxMostras    Capacidade do buffer
   * @return              Número de mostras efectivamente escritas
   */
  int32_t recuperar(float *bufferSaida, int32_t maxMostras);

private:
  bool mActivo{false};
  float mRate{1.0f};
  int32_t mFrecuenciaMostra{48000};

  std::unique_ptr<RubberBand::RubberBandStretcher> mStretcher;

  /// Mostras de latencia que aínda quedan por descartar da saída
  int32_t mMostrasDescartar{0};

  /// Buffer pre-alocado para descartar latencia sen facer mallocs no fío de
  /// audio
  std::vector<float> mScratchBuffer;

  /// Descarta mostras de latencia do stretcher (factor común de procesar e
  /// recuperar)
  void descartarLatencia(int &recuperables);
};

} // namespace samplegal
