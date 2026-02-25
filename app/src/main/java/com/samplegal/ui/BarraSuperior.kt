package com.samplegal.ui

import androidx.compose.animation.core.*
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Icon
import androidx.compose.material3.Text
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.drawscope.DrawScope
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.graphics.drawscope.rotate
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp
import com.samplegal.R
import com.samplegal.ui.tema.*
import kotlin.math.*

/**
 * BarraSuperior: barra de control na parte superior do sampler.
 *
 * Contén: botón power, VU meter analóxico, e iconas de acción
 * (cortar, gravar, carpeta, reproducir).
 */
@Composable
fun BarraSuperior(
    motorActivo:       Boolean,
    nivelVU:           Float,
    estaGravando:      Boolean,
    onToggleMotor:     () -> Unit,
    onCortar:          () -> Unit,
    onToggleGravacion: () -> Unit,
    onToggleGravacionSalida: () -> Unit = {},
    estaGravandoSalida: Boolean = false,
    onAbrirFicheiro:   () -> Unit,
    onReproducir:      () -> Unit,
    modifier:          Modifier = Modifier
) {
    Row(
        modifier = modifier
            .fillMaxWidth()
            .padding(horizontal = 8.dp, vertical = 4.dp),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.SpaceBetween
    ) {
        // ── Botón power ───────────────────────────────────────────────────────
        BotонPower(activo = motorActivo, onClick = onToggleMotor)

        Spacer(Modifier.width(8.dp))

        // ── VU meter analóxico ────────────────────────────────────────────────
        VuMeter(
            nivel = nivelVU,
            modifier = Modifier
                .size(width = 140.dp, height = 48.dp)
        )

        Spacer(Modifier.weight(1f))

        // ── Iconas de acción ──────────────────────────────────────────────────
        Row(
            horizontalArrangement = Arrangement.spacedBy(12.dp),
            verticalAlignment     = Alignment.CenterVertically
        ) {
            IconaAccion(
                emoji   = "✂",
                etiqueta = stringResource(R.string.cortar),
                onClick  = onCortar
            )
            IconaAccion(
                emoji    = "⏺",
                etiqueta = stringResource(R.string.gravar),
                activa   = estaGravando,
                corActiva = Alerta,
                onClick  = onToggleGravacion
            )
            IconaAccion(
                emoji     = "📻",
                etiqueta  = "Rec Out",
                activa    = estaGravandoSalida,
                corActiva = AcentoBrillante,
                onClick   = onToggleGravacionSalida
            )
            IconaAccion(
                emoji    = "📁",
                etiqueta = stringResource(R.string.cargar_ficheiro),
                onClick  = onAbrirFicheiro
            )
            IconaAccion(
                emoji    = "▶",
                etiqueta = stringResource(R.string.reproducir),
                onClick  = onReproducir
            )
        }
    }
}

// ── Botón power ───────────────────────────────────────────────────────────────

@Composable
private fun BotонPower(activo: Boolean, onClick: () -> Unit) {
    val cor = if (activo) AcentoPrimario else TextoDesactivado

    Box(
        contentAlignment = Alignment.Center,
        modifier = Modifier
            .size(36.dp)
            .background(FondoTarxeta, RoundedCornerShape(6.dp))
            .border(1.5.dp, cor, RoundedCornerShape(6.dp))
            .clickable(onClick = onClick)
    ) {
        Text(
            text      = "⏻",
            color     = cor,
            style     = com.samplegal.ui.tema.TipografiaApp.headlineMedium.copy(
                fontSize = androidx.compose.ui.unit.TextUnit(
                    20f, androidx.compose.ui.unit.TextUnitType.Sp
                )
            ),
            textAlign = TextAlign.Center
        )
    }
}

// ── VU meter analóxico ────────────────────────────────────────────────────────

@Composable
private fun VuMeter(nivel: Float, modifier: Modifier = Modifier) {
    // Suavizado do nivel para animación da agulla
    val nivelAnimado by animateFloatAsState(
        targetValue  = nivel,
        animationSpec = spring(dampingRatio = 0.6f, stiffness = 80f),
        label        = "vu_meter"
    )

    Box(
        modifier = modifier
            .border(1.5.dp, AcentoSecundario, RoundedCornerShape(4.dp))
            .background(FondoPanel.copy(alpha = 0.5f), RoundedCornerShape(4.dp))
    ) {
        Canvas(modifier = Modifier.fillMaxSize().padding(4.dp)) {
            val w = size.width
            val h = size.height
            val cx = w / 2f
            val cy = h * 0.95f
            val radio = min(w * 0.48f, h * 0.85f)

            // Arco de fondo do VU
            drawArc(
                color      = VuFondo,
                startAngle = 180f,
                sweepAngle = 180f,
                useCenter  = false,
                topLeft    = Offset(cx - radio, cy - radio),
                size       = androidx.compose.ui.geometry.Size(radio * 2, radio * 2),
                style      = Stroke(width = radio * 0.35f)
            )

            // Arco do nivel actual
            drawArc(
                color      = AcentoPrimario.copy(alpha = 0.7f),
                startAngle = 180f,
                sweepAngle = 180f * nivelAnimado,
                useCenter  = false,
                topLeft    = Offset(cx - radio, cy - radio),
                size       = androidx.compose.ui.geometry.Size(radio * 2, radio * 2),
                style      = Stroke(width = radio * 0.28f)
            )

            // Bordo do arco
            drawArc(
                color      = VuBordo,
                startAngle = 180f,
                sweepAngle = 180f,
                useCenter  = false,
                topLeft    = Offset(cx - radio, cy - radio),
                size       = androidx.compose.ui.geometry.Size(radio * 2, radio * 2),
                style      = Stroke(width = 1.5f)
            )

            // Liña base horizontal
            drawLine(
                color       = AcentoSecundario.copy(alpha = 0.5f),
                start       = Offset(cx - radio * 1.1f, cy),
                end         = Offset(cx + radio * 1.1f, cy),
                strokeWidth = 1f
            )

            // Agulla analóxica
            val angulo = Math.toRadians((180.0 + 180.0 * nivelAnimado))
            val lonxAgulla = radio * 0.9f
            val puntaX = cx + cos(angulo).toFloat() * lonxAgulla
            val puntaY = cy + sin(angulo).toFloat() * lonxAgulla

            drawLine(
                color  = AcentoBrillante,
                start  = Offset(cx, cy),
                end    = Offset(puntaX, puntaY),
                strokeWidth = 2f,
                cap    = StrokeCap.Round
            )

            // Punto central da agulla
            drawCircle(color = AcentoPrimario, radius = 3f, center = Offset(cx, cy))
        }
    }
}

// ── Icona de acción ───────────────────────────────────────────────────────────

@Composable
private fun IconaAccion(
    emoji:    String,
    etiqueta: String,
    activa:   Boolean = false,
    corActiva: Color  = AcentoPrimario,
    onClick:  () -> Unit
) {
    val cor = if (activa) corActiva else TextoSecundario

    Box(
        contentAlignment = Alignment.Center,
        modifier = Modifier
            .size(36.dp)
            .clip(RoundedCornerShape(4.dp))
            .clickable(onClick = onClick)
    ) {
        Text(
            text  = emoji,
            color = cor,
            style = TipografiaApp.bodyMedium.copy(
                fontSize = androidx.compose.ui.unit.TextUnit(
                    20f, androidx.compose.ui.unit.TextUnitType.Sp
                )
            ),
            textAlign = TextAlign.Center
        )
    }
}
