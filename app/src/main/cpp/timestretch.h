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
 * TimeStretch: Wrap do procesador profesional RubberBand (R3 / Finer engine).
 *
 * Permite estirar ou comprimir audio no dominio temporal sen alterar o pitch,
 * conservando os transitorios e con bloqueo de fase de calidade profesional.
 *
 * IMPORTANTE: En modo real-time, RubberBand require:
 * 1. Alimentar getPreferredStartPad() mostras de silencio ao inicio
 * 2. Descartar getStartDelay() mostras da saída (latencia interna)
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
   * @param entrada            Punteiro ás mostras orixinais
   * @param numMostrasEntrada  Cantas mostras se lle pasan a procesar
   * @param saida              Vector onde se engaden as mostras producidas polo
   * stretcher
   * @param mostrasDesexadas   (non usado actualmente; recupéranse todas as
   * dispoñibles)
   */
  void procesar(const float *entrada, int32_t numMostrasEntrada,
                std::vector<float> &saida, int32_t mostrasDesexadas);

  /**
   * Recupera mostras xa procesadas sen alimentar novas entradas.
   */
  int32_t recuperar(std::vector<float> &saida, int32_t maxMostras);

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
};

} // namespace samplegal
