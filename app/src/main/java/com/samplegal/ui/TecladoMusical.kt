package com.samplegal.ui

import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.gestures.awaitEachGesture
import androidx.compose.foundation.gestures.awaitFirstDown
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Text
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.input.pointer.*
import androidx.compose.ui.layout.onGloballyPositioned
import androidx.compose.ui.layout.positionInRoot
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.platform.LocalView
import androidx.compose.ui.unit.IntSize
import androidx.compose.ui.unit.dp
import com.samplegal.ui.tema.*

/**
 * Mapeamento das teclas do piano para MIDI.
 * Oitava 4 (Do4 = MIDI 60, La4 = 69 = A440)
 */
private data class Tecla(
    val midi: Int,
    val esNegra: Boolean,
    val nome: String
)

private val TECLAS_PIANO = listOf(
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

/**
 * TecladoMusical: piano en pantalla con soporte multitouch.
 *
 * Permite tocar varios acordes simultáneos e envía os eventos
 * de nota activada/desactivada á ponte JNI.
 */
@Composable
fun TecladoMusical(
    onNotaActivada:    (Int) -> Unit,
    onNotaDesactivada: (Int) -> Unit,
    modifier:          Modifier = Modifier
) {
    val teclasPremidas = remember { mutableStateMapOf<Long, Int>() }

    // ── DESACTIVAR sons do sistema ao tocar (causa de "clics" fantasma) ──
    val view = LocalView.current
    DisposableEffect(Unit) {
        view.isSoundEffectsEnabled = false
        view.isHapticFeedbackEnabled = false
        onDispose {
            view.isSoundEffectsEnabled = true
            view.isHapticFeedbackEnabled = true
        }
    }

    // Só teclas brancas para calcular anchuras
    val brancas = TECLAS_PIANO.filter { !it.esNegra }
    val numBrancas = brancas.size

    var tamanoTotal by remember { mutableStateOf(IntSize.Zero) }
    var posicionGlobal by remember { mutableStateOf(Offset.Zero) }

    Box(
        modifier = modifier
            .fillMaxWidth()
            .height(100.dp)
            .background(FondoSecundario, RoundedCornerShape(topStart = 6.dp, topEnd = 6.dp))
            .border(1.dp, BordoSutil, RoundedCornerShape(topStart = 6.dp, topEnd = 6.dp))
            .onGloballyPositioned { coords ->
                tamanoTotal    = coords.size
                posicionGlobal = coords.positionInRoot()
            }
            .pointerInput(Unit) {
                awaitEachGesture {
                    // Rastrexar todos os punteiros (multitouch)
                    val primeiroBaixada = awaitFirstDown()
                    val notaPrimaria = notaDesdeX(
                        primeiroBaixada.position.x,
                        primeiroBaixada.position.y,
                        tamanoTotal.width.toFloat(),
                        tamanoTotal.height.toFloat()
                    )
                    teclasPremidas[primeiroBaixada.id.value] = notaPrimaria
                    onNotaActivada(notaPrimaria)

                    do {
                        val evento = awaitPointerEvent()
                        evento.changes.forEach { cambio ->
                            val id = cambio.id.value
                            if (cambio.pressed) {
                                val nota = notaDesdeX(
                                    cambio.position.x,
                                    cambio.position.y,
                                    tamanoTotal.width.toFloat(),
                                    tamanoTotal.height.toFloat()
                                )
                                val notaPrevia = teclasPremidas[id]
                                if (notaPrevia != nota) {
                                    notaPrevia?.let { onNotaDesactivada(it) }
                                    teclasPremidas[id] = nota
                                    onNotaActivada(nota)
                                }
                            } else {
                                teclasPremidas.remove(id)?.let { onNotaDesactivada(it) }
                            }
                        }
                    } while (evento.changes.any { it.pressed })

                    teclasPremidas.values.forEach { onNotaDesactivada(it) }
                    teclasPremidas.clear()
                }
            }
    ) {
        // ── Teclas brancas ────────────────────────────────────────────────────
        Row(modifier = Modifier.fillMaxSize()) {
            brancas.forEachIndexed { i, tecla ->
                val premida = teclasPremidas.values.contains(tecla.midi)
                Box(
                    contentAlignment = Alignment.BottomCenter,
                    modifier = Modifier
                        .weight(1f)
                        .fillMaxHeight()
                        .padding(horizontal = 1.dp)
                        .background(
                            if (premida) TeclaPresionada else TeclaBlancaFondo,
                            RoundedCornerShape(bottomStart = 4.dp, bottomEnd = 4.dp)
                        )
                        .border(
                            0.5.dp, BordoSutil,
                            RoundedCornerShape(bottomStart = 4.dp, bottomEnd = 4.dp)
                        )
                ) {
                    if (tecla.nome.isNotEmpty()) {
                        Text(
                            text    = tecla.nome,
                            color   = if (premida) FondoPrincipal else FondoSecundario,
                            style   = TipografiaApp.labelMedium,
                            modifier = Modifier.padding(bottom = 4.dp)
                        )
                    }
                }
            }
        }

        // ── Teclas negras (superpostas) ───────────────────────────────────────
        val anchuraBranca = if (tamanoTotal.width > 0)
            tamanoTotal.width.toFloat() / numBrancas else 0f

        val density = LocalDensity.current

        // Calcular posición X de cada tecla negra
        TECLAS_PIANO.forEachIndexed { i, tecla ->
            if (!tecla.esNegra) return@forEachIndexed
            // Índice na secuencia branca anterior
            val posicionBrancaPrevia = TECLAS_PIANO.take(i).count { !it.esNegra }
            val xCentro = anchuraBranca * posicionBrancaPrevia
            val anchuraNegra = anchuraBranca * 0.6f
            val altNegra = 0.62f

            val premida = teclasPremidas.values.contains(tecla.midi)

            with(density) {
                Box(
                    modifier = Modifier
                        .offset(x = (xCentro - anchuraNegra / 2f).toDp())
                        .width(anchuraNegra.toDp())
                        .fillMaxHeight(altNegra)
                        .background(
                            if (premida) TeclaPresionada.copy(alpha = 0.85f) else TeclaNegra,
                            RoundedCornerShape(bottomStart = 3.dp, bottomEnd = 3.dp)
                        )
                )
            }
        }
    }
}

/** Calcula a nota MIDI correspondente á posición X, Y no teclado */
private fun notaDesdeX(x: Float, y: Float, anchuraTotal: Float, altoTotal: Float): Int {
    val brancas = TECLAS_PIANO.filter { !it.esNegra }
    val numBrancas = brancas.size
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
