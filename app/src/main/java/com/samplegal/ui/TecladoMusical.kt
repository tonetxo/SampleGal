package com.samplegal.ui

import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.gestures.awaitEachGesture
import androidx.compose.foundation.gestures.awaitFirstDown
import androidx.compose.foundation.gestures.detectHorizontalDragGestures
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
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.platform.LocalView
import androidx.compose.ui.unit.IntSize
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.samplegal.ui.tema.*
import kotlin.math.abs

/**
 * TecladoMusical: Teclado multitouch optimizado para latencia cero.
 * Agora inclúe unha barra superior para desprazar a tesitura.
 */
@Composable
fun TecladoMusical(
    onNotaActivada:    (Int) -> Unit,
    onNotaDesactivada: (Int) -> Unit,
    onDesprazar:       (Int) -> Unit,
    teclas:            List<Tecla>,
    modifier:          Modifier = Modifier
) {
    val teclasPremidas = remember { mutableStateMapOf<Long, Int>() }
    var acumuladoArrastre by remember { mutableFloatStateOf(0f) }

    // ── DESACTIVAR sons do sistema ao tocar ──
    val view = LocalView.current
    DisposableEffect(Unit) {
        view.isSoundEffectsEnabled = false
        view.isHapticFeedbackEnabled = false
        onDispose {
            view.isSoundEffectsEnabled = true
            view.isHapticFeedbackEnabled = true
        }
    }

    var tamanoTeclas by remember { mutableStateOf(IntSize.Zero) }

    Column(
        modifier = modifier
            .fillMaxWidth()
            .height(130.dp) // Altura total aumentada
            .background(FondoSecundario, RoundedCornerShape(topStart = 8.dp, topEnd = 8.dp))
            .border(1.dp, BordoSutil, RoundedCornerShape(topStart = 8.dp, topEnd = 8.dp))
    ) {
        // ── 1. Barra de arrastre (Tesitura) ──────────────────────────────────
        Box(
            modifier = Modifier
                .fillMaxWidth()
                .height(24.dp)
                .background(BordoSutil.copy(alpha = 0.2f))
                .pointerInput(Unit) {
                    detectHorizontalDragGestures { change, dragAmount ->
                        change.consume()
                        acumuladoArrastre += dragAmount
                        
                        // Sensibilidade: desprazamos unha tecla branca cada ~60px
                        if (abs(acumuladoArrastre) > 60f) {
                            val direccion = if (acumuladoArrastre > 0) -1 else 1
                            onDesprazar(direccion)
                            acumuladoArrastre = 0f
                        }
                    }
                },
            contentAlignment = Alignment.Center
        ) {
            Row(
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.Center
            ) {
                repeat(3) {
                    Box(Modifier.size(4.dp).background(AcentoPrimario.copy(alpha = 0.5f), RoundedCornerShape(50)))
                    Spacer(Modifier.width(8.dp))
                }
                Text(
                    text = "ARRASAR PARA MOVER OITAVAS",
                    style = TipografiaApp.labelSmall.copy(fontSize = 9.sp),
                    color = TextoSecundario.copy(alpha = 0.7f)
                )
                Spacer(Modifier.width(8.dp))
                repeat(3) {
                    Box(Modifier.size(4.dp).background(AcentoPrimario.copy(alpha = 0.5f), RoundedCornerShape(50)))
                    if (it < 2) Spacer(Modifier.width(8.dp))
                }
            }
        }

        // ── 2. Area de teclas ────────────────────────────────────────────────
        Box(
            modifier = Modifier
                .fillMaxWidth()
                .weight(1f)
                .onGloballyPositioned { coords ->
                    tamanoTeclas = coords.size
                }
                .pointerInput(teclas) {
                    awaitEachGesture {
                        val primeiroBaixada = awaitFirstDown()
                        val notaPrimaria = PianoModel.notaDesdePosicion(
                            primeiroBaixada.position.x,
                            primeiroBaixada.position.y,
                            tamanoTeclas,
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
                                        tamanoTeclas,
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
            
            // ── Teclas brancas ───────────────────────────────────────────────
            Row(modifier = Modifier.fillMaxSize()) {
                for (tecla in brancas) {
                    val premida = teclasPremidas.values.contains(tecla.midi)
                    PianoKeyBlanca(tecla = tecla, premida = premida, modifier = Modifier.weight(1f))
                }
            }

            // ── Teclas negras (superpostas) ──────────────────────────────────
            val anchuraBranca = if (tamanoTeclas.width > 0)
                tamanoTeclas.width.toFloat() / numBrancas else 0f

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
                            .border(0.5.dp, BordoSutil, RoundedCornerShape(bottomStart = 3.dp, bottomEnd = 3.dp))
                    )
                }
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
                style   = TipografiaApp.labelMedium.copy(fontSize = 10.sp),
                modifier = Modifier.padding(bottom = 4.dp)
            )
        }
    }
}
