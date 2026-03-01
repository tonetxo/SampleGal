package com.samplegal.ui

import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.unit.IntSize

/**
 * Mapeamento das teclas do piano para MIDI.
 * Oitava 4 (Do4 = MIDI 60, La4 = 69 = A440)
 */
data class Tecla(
    val midi: Int,
    val esNegra: Boolean,
    val nome: String
)

object PianoModel {
    val TECLAS_PIANO = listOf(
        Tecla(60, false, "Do"),  // Do4
        Tecla(61, true,  ""),    // Do#4
        Tecla(62, false, "Re"),
        Tecla(63, true,  ""),    // Re#4
        Tecla(64, false, "Mi"),
        Tecla(65, false, "Fa"),
        Tecla(66, true,  ""),    // Fa#4
        Tecla(67, false, "Sol"),
        Tecla(68, true,  ""),    // Sol#4
        Tecla(69, false, "La"),
        Tecla(70, true,  ""),    // La#4
        Tecla(71, false, "Si"),
        Tecla(72, false, "Do"),  // Do5
    )

    val brancas = TECLAS_PIANO.filter { !it.esNegra }
    val numBrancas = brancas.size

    /** Calcula a nota MIDI correspondente á posición X, Y no teclado */
    fun notaDesdePosicion(x: Float, y: Float, tamano: IntSize): Int {
        val anchuraTotal = tamano.width.toFloat()
        val altoTotal = tamano.height.toFloat()
        val anchuraBranca = anchuraTotal / numBrancas

        // Altura das negras (debe coincidir co valor usado no debuxo: 0.62f)
        val altNegra = 0.62f

        if (y < altoTotal * altNegra) {
            // Comprobar teclas negras
            TECLAS_PIANO.forEachIndexed { i, tecla ->
                if (tecla.esNegra) {
                    val posicionBrancaPrevia = TECLAS_PIANO.take(i).count { !it.esNegra }
                    val xCentro = anchuraBranca * posicionBrancaPrevia
                    val anchuraNegra = anchuraBranca * 0.6f
                    val xMin = xCentro - anchuraNegra / 2f
                    val xMax = xCentro + anchuraNegra / 2f

                    if (x in xMin..xMax) {
                        return tecla.midi
                    }
                }
            }
        }

        // Se non é negra, devolvemos a branca correspondente
        val indice = (x / anchuraBranca).toInt().coerceIn(0, numBrancas - 1)
        return brancas[indice].midi
    }
}
