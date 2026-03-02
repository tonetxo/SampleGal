package com.samplegal.ui

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.gestures.detectDragGestures
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Text
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.ExperimentalComposeUiApi
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.StrokeJoin
import androidx.compose.ui.graphics.drawscope.Fill
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.platform.LocalViewConfiguration
import androidx.compose.ui.unit.dp
import com.samplegal.ui.tema.*
import kotlin.math.*

/**
 * EditorADSR: editor gráfico de envelope ADSR con puntos arrastrables.
 *
 * Visualiza a curva ADSR e permite axustar os 4 parámetros arrastando
 * os puntos de control directamente sobre o gráfico.
 *
 * @param ataque   tempo de ataque en segundos (0.001 – 2.0)
 * @param decay    tempo de decay en segundos (0.001 – 2.0)
 * @param sustain  nivel de sustain (0.0 – 1.0)
 * @param release  tempo de release en segundos (0.001 – 5.0)
 * @param onCambio callback con (ataque, decay, sustain, release)
 */
@OptIn(ExperimentalComposeUiApi::class)
@Composable
fun EditorADSR(
    ataque: Float,
    decay: Float,
    sustain: Float,
    release: Float,
    onCambio: (ataque: Float, decay: Float, sustain: Float, release: Float) -> Unit,
    modifier: Modifier = Modifier
) {
    // Rangos dos parámetros
    val minAtaque  = 0.001f
    val maxAtaque  = 1.0f
    val maxDecay   = 2.0f
    val maxRelease = 5.0f

    // Proporcións horizontais fixas: A=25%, D=25%, S=25%, R=25% do ancho
    val fracA = 0.25f
    val fracD = 0.25f
    val fracS = 0.25f
    val fracR = 0.25f

    // Refs actualizadas para que os callbacks sempre lean os valores máis recentes
    // (sen isto, pointerInput(Unit) captura valores obsoletos)
    val ataqueRef  = rememberUpdatedState(ataque)
    val decayRef   = rememberUpdatedState(decay)
    val sustainRef = rememberUpdatedState(sustain)
    val releaseRef = rememberUpdatedState(release)
    val onCambioRef = rememberUpdatedState(onCambio)

    // Punto arrastado actualmente (-1 = ningún, 0=A, 1=D, 2=S, 3=R)
    var puntoActivo by remember { mutableIntStateOf(-1) }

    Column(modifier = modifier) {
        // Título
        Text(
            text = "ADSR",
            color = AcentoPrimario,
            style = TipografiaApp.labelMedium,
            modifier = Modifier.padding(start = 4.dp, bottom = 2.dp)
        )

        Box(
            modifier = Modifier
                .fillMaxWidth()
                .height(90.dp)
                .background(FondoPanel, RoundedCornerShape(6.dp))
                .border(1.dp, BordoSutil, RoundedCornerShape(6.dp))
        ) {
            // Etiquetas de valores
            Row(
                modifier = Modifier
                    .fillMaxWidth()
                    .align(Alignment.BottomCenter)
                    .padding(start = 20.dp, top = 2.dp, end = 8.dp, bottom = 2.dp),
                horizontalArrangement = Arrangement.SpaceBetween
            ) {
                Text("A:${formatMs(ataque)}", color = TextoSecundario, style = TipografiaApp.labelMedium)
                Text("D:${formatMs(decay)}", color = TextoSecundario, style = TipografiaApp.labelMedium)
                Text("S:${(sustain * 100).toInt()}%", color = TextoSecundario, style = TipografiaApp.labelMedium)
                Text("R:${formatMs(release)}", color = TextoSecundario, style = TipografiaApp.labelMedium)
            }

            Canvas(
                modifier = Modifier
                    .fillMaxSize()
                    .padding(start = 24.dp, top = 12.dp, end = 12.dp, bottom = 12.dp)
                    .pointerInput(Unit) {
                        detectDragGestures(
                            onDragStart = { offset ->
                                val w = size.width.toFloat()
                                val h = size.height.toFloat()
                                val pad = 16f

                                // Ler valores actuais vía refs
                                val a = ataqueRef.value
                                val d = decayRef.value
                                val s = sustainRef.value
                                val r = releaseRef.value

                                // Calcular posicións dos puntos
                                val puntos = calcularPuntos(
                                    w, h, pad, a, d, s, r,
                                    minAtaque, maxAtaque, maxDecay, maxRelease,
                                    fracA, fracD, fracS, fracR
                                )

                                // Atopar o punto máis próximo ao toque (radio amplo para facilitar)
                                val distancias = puntos.mapIndexed { i, p ->
                                    i to (offset - p).getDistance()
                                }
                                val (idx, dist) = distancias.minByOrNull { it.second }!!
                                puntoActivo = if (dist < 80f) idx else -1
                            },
                            onDrag = { change, _ ->
                                change.consume()
                                if (puntoActivo < 0) return@detectDragGestures

                                val w = size.width.toFloat()
                                val h = size.height.toFloat()
                                val pad = 16f
                                val areaW = w - pad * 2
                                val areaH = h - pad * 2
                                val pos = change.position

                                // Ler valores actuais vía refs
                                val a = ataqueRef.value
                                val d = decayRef.value
                                val s = sustainRef.value
                                val r = releaseRef.value

                                when (puntoActivo) {
                                    0 -> { // Attack: mover horizontalmente (Cúbico)
                                        val fraction = ((pos.x - pad) / (areaW * fracA)).coerceIn(0f, 1f)
                                        // Mapeo cúbico: min + fraction^3 * (max - min)
                                        val v = minAtaque + fraction.pow(3) * (maxAtaque - minAtaque)
                                        onCambioRef.value(v, d, s, r)
                                    }
                                    1 -> { // Decay: mover horizontalmente + verticalmente (sustain)
                                        val xStart = pad + areaW * fracA
                                        val x = ((pos.x - xStart) / (areaW * fracD)).coerceIn(0.005f / maxDecay, 1f)
                                        val y = 1f - ((pos.y - pad) / areaH).coerceIn(0f, 1f)
                                        onCambioRef.value(a, x * maxDecay, y, r)
                                    }
                                    2 -> { // Sustain: mover verticalmente
                                        val y = 1f - ((pos.y - pad) / areaH).coerceIn(0f, 1f)
                                        onCambioRef.value(a, d, y, r)
                                    }
                                    3 -> { // Release: mover horizontalmente
                                        val xStart = pad + areaW * (fracA + fracD + fracS)
                                        val x = ((pos.x - xStart) / (areaW * fracR)).coerceIn(0.005f / maxRelease, 1f)
                                        onCambioRef.value(a, d, s, x * maxRelease)
                                    }
                                }
                            },
                            onDragEnd = { puntoActivo = -1 },
                            onDragCancel = { puntoActivo = -1 }
                        )
                    }
            ) {
                val w = size.width
                val h = size.height
                val pad = 16f
                val areaW = w - pad * 2
                val areaH = h - pad * 2

                // Posicións dos puntos ADSR
                val puntos = calcularPuntos(
                    w, h, pad, ataque, decay, sustain, release,
                    minAtaque, maxAtaque, maxDecay, maxRelease,
                    fracA, fracD, fracS, fracR
                )

                val pOrixe = Offset(pad, h - pad) // (0, 0)
                val pAtaque = puntos[0]             // pico do ataque (1.0)
                val pDecay = puntos[1]              // fin do decay (sustain)
                val pSustain = puntos[2]            // fin do sustain
                val pRelease = puntos[3]            // fin do release (0)

                // Curva ADSR (área sombreada)
                val pathArea = Path().apply {
                    moveTo(pOrixe.x, pOrixe.y)
                    lineTo(pAtaque.x, pAtaque.y)
                    lineTo(pDecay.x, pDecay.y)
                    lineTo(pSustain.x, pSustain.y)
                    lineTo(pRelease.x, pRelease.y)
                    lineTo(pRelease.x, h - pad)
                    close()
                }
                drawPath(
                    path = pathArea,
                    color = AcentoPrimario.copy(alpha = 0.15f),
                    style = Fill
                )

                // Liña da curva ADSR
                val pathLinea = Path().apply {
                    moveTo(pOrixe.x, pOrixe.y)
                    lineTo(pAtaque.x, pAtaque.y)
                    lineTo(pDecay.x, pDecay.y)
                    lineTo(pSustain.x, pSustain.y)
                    lineTo(pRelease.x, pRelease.y)
                }
                drawPath(
                    path = pathLinea,
                    color = AcentoPrimario,
                    style = Stroke(
                        width = 2.5f,
                        cap = StrokeCap.Round,
                        join = StrokeJoin.Round
                    )
                )

                // Liña base (nivel 0)
                drawLine(
                    color = BordoSutil,
                    start = Offset(pad, h - pad),
                    end = Offset(w - pad, h - pad),
                    strokeWidth = 1f
                )

                // Liña de sustain (horizontal)
                val sustainY = h - pad - sustain * areaH
                drawLine(
                    color = TextoDesactivado,
                    start = Offset(pad, sustainY),
                    end = Offset(w - pad, sustainY),
                    strokeWidth = 1f
                )

                // Puntos de control arrastrables
                val radioNormal = 8f
                val radioActivo = 12f

                for (i in puntos.indices) {
                    val r = if (i == puntoActivo) radioActivo else radioNormal
                    // Sombra/resplandor
                    drawCircle(
                        color = AcentoBrillante.copy(alpha = if (i == puntoActivo) 0.5f else 0.2f),
                        radius = r + 5f,
                        center = puntos[i]
                    )
                    // Punto sólido
                    drawCircle(
                        color = if (i == puntoActivo) AcentoBrillante else AcentoPrimario,
                        radius = r,
                        center = puntos[i]
                    )
                }
            }
        }
    }
}

/** Calcula as posicións dos 4 puntos ADSR no canvas */
private fun calcularPuntos(
    w: Float, h: Float, pad: Float,
    ataque: Float, decay: Float, sustain: Float, release: Float,
    minAtaque: Float, maxAtaque: Float, maxDecay: Float, maxRelease: Float,
    fracA: Float, fracD: Float, fracS: Float, fracR: Float
): List<Offset> {
    val areaW = w - pad * 2
    val areaH = h - pad * 2

    // P0: Pico do ataque (arriba, x proporcional ao tempo CÚBICO)
    // ratio = ((ataque - min) / (max - min)) ^ (1/3)
    val scaleRange = maxAtaque - minAtaque
    val cubicRatio = ((ataque - minAtaque) / scaleRange).coerceIn(0f, 1f).pow(1f/3f)
    
    val xA = pad + cubicRatio * areaW * fracA
    val yA = pad  // tope = nivel 1.0

    // P1: Fin do decay (baixada a sustain)
    val xD = pad + areaW * fracA + (decay / maxDecay).coerceIn(0f, 1f) * areaW * fracD
    val yD = h - pad - sustain * areaH

    // P2: Fin do sustain (mantén nivel)
    val xS = pad + areaW * (fracA + fracD + fracS)
    val yS = yD

    // P3: Fin do release (baixada a 0)
    val xR = pad + areaW * (fracA + fracD + fracS) + (release / maxRelease).coerceIn(0f, 1f) * areaW * fracR
    val yR = h - pad

    return listOf(
        Offset(xA, yA),
        Offset(xD, yD),
        Offset(xS, yS),
        Offset(xR, yR)
    )
}

/** Formatea un tempo en segundos como milisegundos */
private fun formatMs(segundos: Float): String {
    val ms = (segundos * 1000).toInt()
    return if (ms < 1000) "${ms}ms" else "${"%.1f".format(segundos)}s"
}
