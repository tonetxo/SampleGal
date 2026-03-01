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
    private val NOMES_NOTAS = listOf("Do", "Do#", "Re", "Re#", "Mi", "Fa", "Fa#", "Sol", "Sol#", "La", "La#", "Si")

    /** Xera unha lista de teclas MIDI para un rango dado */
    fun xerarTeclas(desdeMidi: Int, ataMidi: Int): List<Tecla> {
        return (desdeMidi..ataMidi).map { midi ->
            val notaInOctave = midi % 12
            val esNegra = notaInOctave in listOf(1, 3, 6, 8, 10)
            val nome = if (!esNegra) NOMES_NOTAS[notaInOctave] else ""
            Tecla(midi, esNegra, nome)
        }
    }

    /** Calcula a nota MIDI correspondente á posición X, Y no teclado */
    fun notaDesdePosicion(x: Float, y: Float, tamano: IntSize, teclas: List<Tecla>): Int {
        val brancas = teclas.filter { !it.esNegra }
        val numBrancas = brancas.size
        val anchuraTotal = tamano.width.toFloat()
        val altoTotal = tamano.height.toFloat()
        val anchuraBranca = anchuraTotal / numBrancas

        // Altura das negras (debe coincidir co valor usado no debuxo: 0.62f)
        val altNegra = 0.62f

        if (y < altoTotal * altNegra) {
            // Comprobar teclas negras
            teclas.forEachIndexed { i, tecla ->
                if (tecla.esNegra) {
                    val posicionBrancaPrevia = teclas.take(i).count { !it.esNegra }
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
