package com.samplegal.ui

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.gestures.awaitEachGesture
import androidx.compose.foundation.gestures.awaitFirstDown
import androidx.compose.foundation.gestures.drag
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Text
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.input.pointer.*
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.unit.dp
import com.samplegal.ui.tema.*
import kotlin.math.PI
import kotlin.math.abs
import kotlin.math.sin

/**
 * VisorOnda – Visor de onda con marcadores de bucle arrastrables e indicador de tempo.
 *
 * Coordenadas:
 *   posición normalizada  p ∈ [0, 1]  →  pantalla  x = p · zoom · w + panX
 *   pantalla  x                       →  p = (x − panX) / (zoom · w)
 */
@Composable
fun VisorOnda(
    datosMostra:     FloatArray?,
    inicioBucle:     Float,
    finBucle:        Float,
    posicionActual:  () -> Float = { -1.0f },
    onInicioBucle:   (Float) -> Unit,
    onFinBucle:      (Float) -> Unit,
    modifier:        Modifier = Modifier
) {
    var zoom by remember { mutableStateOf(1f) }
    var panX by remember { mutableStateOf(0f) }

    val density       = LocalDensity.current
    val limiarToquePx = with(density) { 40.dp.toPx() }
    val handleSizePx  = with(density) { 20.dp.toPx() }

    // rememberUpdatedState: ler valores frescos dentro de pointerInput(Unit)
    val curInicio   by rememberUpdatedState(inicioBucle)
    val curFin      by rememberUpdatedState(finBucle)
    val curZoom     by rememberUpdatedState(zoom)
    val curPanX     by rememberUpdatedState(panX)
    val curOnInicio by rememberUpdatedState(onInicioBucle)
    val curOnFin    by rememberUpdatedState(onFinBucle)

    Box(
        modifier = modifier
            .background(FondoPanel, RoundedCornerShape(6.dp))
            .border(2.dp, AcentoSecundario, RoundedCornerShape(6.dp))
    ) {
        Canvas(
            modifier = Modifier
                .fillMaxSize()
                .pointerInput(Unit) {
                    // Xesto único: arrastre de marcadores + zoom/pan
                    awaitEachGesture {
                        val down = awaitFirstDown(requireUnconsumed = false)
                        val w = size.width.toFloat()

                        fun pToX(p: Float): Float = p * curZoom * w + curPanX
                        fun xToP(x: Float): Float = (x - curPanX) / (curZoom * w)

                        val xInicio = pToX(curInicio)
                        val xFin    = pToX(curFin)
                        val touchX  = down.position.x

                        val distInicio = abs(touchX - xInicio)
                        val distFin    = abs(touchX - xFin)

                        val arrastrando = when {
                            distInicio <= limiarToquePx && distInicio <= distFin -> 1
                            distFin <= limiarToquePx -> 2
                            else -> 0
                        }

                        if (arrastrando != 0) {
                            down.consume()
                            val pointerId = down.id

                            while (true) {
                                val ev = awaitPointerEvent()
                                val change = ev.changes.firstOrNull { it.id == pointerId }
                                    ?: ev.changes.firstOrNull()
                                if (change == null || !change.pressed) break
                                change.consume()
                                val novo = xToP(change.position.x).coerceIn(0f, 1f)
                                if (arrastrando == 1) {
                                    curOnInicio(novo.coerceAtMost(curFin - 0.005f))
                                } else {
                                    curOnFin(novo.coerceAtLeast(curInicio + 0.005f))
                                }
                            }
                        } else {
                            var prevCentroid = down.position
                            var prevSpan = 0f
                            var pointCount = 1

                            while (true) {
                                val ev = awaitPointerEvent()
                                val pressed = ev.changes.filter { it.pressed }
                                if (pressed.isEmpty()) break

                                val centroid = Offset(
                                    pressed.map { it.position.x }.average().toFloat(),
                                    pressed.map { it.position.y }.average().toFloat()
                                )

                                if (pressed.size >= 2) {
                                    val span = pressed.let { pts ->
                                        val xs = pts.map { it.position.x }
                                        xs.max() - xs.min()
                                    }
                                    if (prevSpan > 1f && span > 1f && pointCount == pressed.size) {
                                        val zoomDelta = span / prevSpan
                                        val novoZoom = (zoom * zoomDelta).coerceIn(1f, 100f)
                                        
                                        if (novoZoom != zoom) {
                                            // 1. Que punto da onda 'p' está baixo o centroid agora mesmo?
                                            val pCentroid = (centroid.x - panX) / (zoom * w)
                                            // 2. Aplicamos o novo zoom
                                            zoom = novoZoom
                                            // 3. Recalculamos panX para que 'pCentroid' siga baixo do mesmo centroid.x
                                            panX = centroid.x - pCentroid * zoom * w
                                        }
                                    }
                                    prevSpan = span
                                } else {
                                    prevSpan = 0f
                                }

                                if (pointCount == pressed.size) {
                                    val dx = centroid.x - prevCentroid.x
                                    panX = (panX + dx).coerceIn(
                                        -(w * (zoom - 1f)), 0f
                                    )
                                }

                                prevCentroid = centroid
                                pointCount = pressed.size
                                ev.changes.forEach { it.consume() }
                            }
                        }
                    }
                }
        ) {
            val w  = size.width
            val h  = size.height
            val cy = h / 2f

            fun pToX(p: Float): Float = p * zoom * w + panX

            // ── Grade ────────────────────────────────────────────────────────
            drawLine(TextoDesactivado, Offset(0f, cy), Offset(w, cy), strokeWidth = 1.2f)
            for (i in 1..3) {
                val y = h * i / 4f
                drawLine(BordoSutil.copy(alpha = 0.4f), Offset(0f, y), Offset(w, y), strokeWidth = 0.5f)
            }

            // ── Forma de onda ────────────────────────────────────────────────
            val datos = datosMostra
            if (datos != null && datos.isNotEmpty()) {
                val ruta = Path()
                var primeiro = true
                for (px in 0 until w.toInt()) {
                    val p   = (px - panX) / (zoom * w)
                    val idx = (p * datos.size).toInt().coerceIn(0, datos.size - 1)
                    val py  = cy - datos[idx] * cy * 0.9f
                    if (primeiro) { ruta.moveTo(px.toFloat(), py); primeiro = false }
                    else ruta.lineTo(px.toFloat(), py)
                }
                drawPath(ruta, AcentoPrimario, style = Stroke(width = 1.5f, cap = StrokeCap.Round))
            } else {
                val ruta = Path()
                for (px in 0 until w.toInt()) {
                    val t  = px / w * PI * 4
                    val py = cy + sin(t).toFloat() * h * 0.2f
                    if (px == 0) ruta.moveTo(px.toFloat(), py) else ruta.lineTo(px.toFloat(), py)
                }
                drawPath(ruta, AcentoPrimario.copy(alpha = 0.3f), style = Stroke(width = 1f))
            }

            // ── Marcadores de bucle ──────────────────────────────────────────
            val xI = pToX(inicioBucle)
            val xF = pToX(finBucle)
            val hs = handleSizePx

            // Zona resaltada
            val clI = xI.coerceIn(0f, w); val clF = xF.coerceIn(0f, w)
            if (clF > clI) {
                drawRect(AcentoPrimario.copy(alpha = 0.12f),
                    topLeft = Offset(clI, 0f),
                    size = androidx.compose.ui.geometry.Size(clF - clI, h))
            }

            // Marcador INICIO
            if (xI in -100f..w + 100f) {
                drawLine(AcentoBrillante, Offset(xI, 0f), Offset(xI, h), strokeWidth = 3f)
                drawPath(Path().apply {
                    moveTo(xI, 0f); lineTo(xI + hs, hs * 0.6f); lineTo(xI, hs * 1.2f); close()
                }, AcentoBrillante)
                drawPath(Path().apply {
                    moveTo(xI, h); lineTo(xI + hs, h - hs * 0.6f); lineTo(xI, h - hs * 1.2f); close()
                }, AcentoBrillante)
            }

            // Marcador FIN
            if (xF in -100f..w + 100f) {
                drawLine(AcentoSecundario, Offset(xF, 0f), Offset(xF, h), strokeWidth = 3f)
                drawPath(Path().apply {
                    moveTo(xF, 0f); lineTo(xF - hs, hs * 0.6f); lineTo(xF, hs * 1.2f); close()
                }, AcentoSecundario)
                drawPath(Path().apply {
                    moveTo(xF, h); lineTo(xF - hs, h - hs * 0.6f); lineTo(xF, h - hs * 1.2f); close()
                }, AcentoSecundario)
            }

            // ── Indicador de tempo ───────────────────────────────────────────
            val pos = posicionActual()
            if (pos >= 0f) {
                val xPlay = pToX(pos)
                if (xPlay in 0f..w) {
                    drawLine(
                        androidx.compose.ui.graphics.Color.White,
                        Offset(xPlay, 0f), Offset(xPlay, h), strokeWidth = 2f
                    )
                    drawCircle(
                        androidx.compose.ui.graphics.Color.White,
                        radius = 4f, center = Offset(xPlay, 4f)
                    )
                }
            }
        }

        // ── Etiquetas ────────────────────────────────────────────────────────
        Row(
            modifier = Modifier.align(Alignment.TopStart).padding(start = 28.dp, top = 4.dp),
            horizontalArrangement = Arrangement.spacedBy(8.dp)
        ) {
            Text("[ ${(inicioBucle * 100).toInt()}%", color = AcentoBrillante, style = TipografiaApp.labelMedium)
            Text("${(finBucle * 100).toInt()}% ]", color = AcentoSecundario, style = TipografiaApp.labelMedium)
        }

        Text(
            "×${String.format(java.util.Locale.ROOT, "%.1f", zoom)}",
            color = TextoSecundario, style = TipografiaApp.labelMedium,
            modifier = Modifier.align(Alignment.BottomEnd).padding(4.dp)
        )
    }
}
