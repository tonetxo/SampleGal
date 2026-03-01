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

@Composable
fun TecladoMusical(
    onNotaActivada:    (Int) -> Unit,
    onNotaDesactivada: (Int) -> Unit,
    teclas:            List<Tecla>,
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

    var tamanoTotal by remember { mutableStateOf(IntSize.Zero) }

    Box(
        modifier = modifier
            .fillMaxWidth()
            .height(100.dp)
            .background(FondoSecundario, RoundedCornerShape(topStart = 6.dp, topEnd = 6.dp))
            .border(1.dp, BordoSutil, RoundedCornerShape(topStart = 6.dp, topEnd = 6.dp))
            .onGloballyPositioned { coords ->
                tamanoTotal = coords.size
            }
            .pointerInput(teclas) {
                awaitEachGesture {
                    val primeiroBaixada = awaitFirstDown()
                    val notaPrimaria = PianoModel.notaDesdePosicion(
                        primeiroBaixada.position.x,
                        primeiroBaixada.position.y,
                        tamanoTotal,
                        teclas
                    )
                    teclasPremidas[primeiroBaixada.id.value] = notaPrimaria
                    onNotaActivada(notaPrimaria)

                    do {
                        val evento = awaitPointerEvent()
                        evento.changes.forEach { cambio ->
                            val id = cambio.id.value
                            if (cambio.pressed) {
                                val nota = PianoModel.notaDesdePosicion(
                                    cambio.position.x,
                                    cambio.position.y,
                                    tamanoTotal,
                                    teclas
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
        val brancas = teclas.filter { !it.esNegra }
        val numBrancas = brancas.size
        
        // ── Teclas brancas ────────────────────────────────────────────────────
        Row(modifier = Modifier.fillMaxSize()) {
            for (tecla in brancas) {
                val premida = teclasPremidas.values.contains(tecla.midi)
                PianoKeyBlanca(tecla = tecla, premida = premida, modifier = Modifier.weight(1f))
            }
        }

        // ── Teclas negras (superpostas) ───────────────────────────────────────
        val anchuraBranca = if (tamanoTotal.width > 0)
            tamanoTotal.width.toFloat() / numBrancas else 0f

        val density = LocalDensity.current

        for ((i, tecla) in teclas.withIndex()) {
            if (!tecla.esNegra) continue
            
            val posicionBrancaPrevia = teclas.take(i).count { !it.esNegra }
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

@Composable
private fun PianoKeyBlanca(
    tecla: Tecla,
    premida: Boolean,
    modifier: Modifier = Modifier
) {
    Box(
        contentAlignment = Alignment.BottomCenter,
        modifier = modifier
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
