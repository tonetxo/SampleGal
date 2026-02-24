package com.samplegal.ui

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.gestures.*
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Text
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.input.pointer.*
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.unit.dp
import com.samplegal.R
import com.samplegal.ui.tema.*
import kotlin.math.max
import kotlin.math.min

/**
 * VisorOnda: visualizador central da forma de onda da mostra.
 *
 * - Debuxo PCM con liña ámbar sobre fondo escuro
 * - Marcadores de inicio/fin de bucle arrastrables
 * - Zoom vía belisco e desprazamento (pan) vía arrastre
 * - Estilo vintage con bordo laranxa/ámbar
 */
@Composable
fun VisorOnda(
    datosMostra:     FloatArray?,
    inicioBucle:     Float,          // 0.0–1.0 relativo ao total
    finBucle:        Float,          // 0.0–1.0 relativo ao total
    onInicioBucle:   (Float) -> Unit,
    onFinBucle:      (Float) -> Unit,
    modifier:        Modifier = Modifier
) {
    var zoom  by remember { mutableStateOf(1f) }
    var panX  by remember { mutableStateOf(0f) }  // desplazamento en píxeles

    Box(
        modifier = modifier
            .background(FondoPanel, RoundedCornerShape(6.dp))
            .border(2.dp, AcentoSecundario, RoundedCornerShape(6.dp))
            .aspectRatio(2.5f)
    ) {
        Canvas(
            modifier = Modifier
                .fillMaxSize()
                .pointerInput(Unit) {
                    // Belisco para zoom + arrastre para pan
                    detectTransformGestures { _, pan, zoomDelta, _ ->
                        zoom  = (zoom * zoomDelta).coerceIn(1f, 20f)
                        panX  = (panX + pan.x).coerceIn(
                            -(size.width * (zoom - 1f)), 0f
                        )
                    }
                }
        ) {
            val w = size.width
            val h = size.height
            val cy = h / 2f

            // ── Fondo e grade ------------------------------------------------
            // Liña central
            drawLine(
                color       = BordoSutil,
                start       = Offset(0f, cy),
                end         = Offset(w, cy),
                strokeWidth = 1f
            )

            // Liñas de grade horizontais
            for (i in 1..3) {
                val y = h * i / 4f
                drawLine(
                    color       = BordoSutil.copy(alpha = 0.4f),
                    start       = Offset(0f, y),
                    end         = Offset(w, y),
                    strokeWidth = 0.5f
                )
            }

            // ── Forma de onda ------------------------------------------------
            val datos = datosMostra
            if (datos != null && datos.isNotEmpty()) {
                val pasoBase  = datos.size.toFloat() / w
                val paso      = pasoBase / zoom
                val offsetMostra = (-panX / w * datos.size / zoom).coerceIn(
                    0f, (datos.size * (1f - 1f/zoom)).coerceAtLeast(0f)
                ).toInt()

                val ruta = Path()
                var primeiro = true

                for (px in 0 until w.toInt()) {
                    val idx = (offsetMostra + px * paso).toInt()
                        .coerceIn(0, datos.size - 1)
                    val amplitude = datos[idx]
                    val py = cy - amplitude * cy * 0.9f

                    if (primeiro) {
                        ruta.moveTo(px.toFloat(), py)
                        primeiro = false
                    } else {
                        ruta.lineTo(px.toFloat(), py)
                    }
                }

                drawPath(
                    path  = ruta,
                    color = AcentoPrimario,
                    style = Stroke(width = 1.5f, cap = StrokeCap.Round)
                )
            } else {
                // Sen mostra: debuxar liña sinusoidal decorativa
                val ruta = Path()
                for (px in 0 until w.toInt()) {
                    val t  = px / w * Math.PI * 4
                    val py = cy + kotlin.math.sin(t).toFloat() * h * 0.2f
                    if (px == 0) ruta.moveTo(px.toFloat(), py)
                    else ruta.lineTo(px.toFloat(), py)
                }
                drawPath(
                    path  = ruta,
                    color = AcentoPrimario.copy(alpha = 0.3f),
                    style = Stroke(width = 1f)
                )
            }

            // ── Marcadores de bucle -----------------------------------------
            val xInicio = inicioBucle * w
            val xFin    = finBucle    * w

            // Zona de bucle resaltada
            drawRect(
                color     = AcentoPrimario.copy(alpha = 0.08f),
                topLeft   = Offset(xInicio, 0f),
                size      = androidx.compose.ui.geometry.Size(xFin - xInicio, h)
            )

            // Liña de inicio de bucle
            drawLine(
                color       = AcentoBrillante,
                start       = Offset(xInicio, 0f),
                end         = Offset(xInicio, h),
                strokeWidth = 2f
            )
            // Liña de fin de bucle
            drawLine(
                color       = AcentoSecundario,
                start       = Offset(xFin, 0f),
                end         = Offset(xFin, h),
                strokeWidth = 2f
            )
        }

        // ── Etiquetas dos marcadores -----------------------------------------
        Row(
            modifier = Modifier
                .align(Alignment.TopStart)
                .padding(4.dp),
            horizontalArrangement = Arrangement.spacedBy(8.dp)
        ) {
            Text(
                text  = "[ ${(inicioBucle * 100).toInt()}%",
                color = AcentoBrillante,
                style = TipografiaApp.labelMedium
            )
            Text(
                text  = "${(finBucle * 100).toInt()}% ]",
                color = AcentoSecundario,
                style = TipografiaApp.labelMedium
            )
        }

        // Indicador de zoom
        Text(
            text     = "×${String.format("%.1f", zoom)}",
            color    = TextoSecundario,
            style    = TipografiaApp.labelMedium,
            modifier = Modifier
                .align(Alignment.BottomEnd)
                .padding(4.dp)
        )
    }
}
