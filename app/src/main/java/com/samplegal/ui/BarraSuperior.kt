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
    onAbrirFicheiro:   () -> Unit,
    onReproducir:      () -> Unit,
    modifier:          Modifier = Modifier
) {
    Row(
        modifier = modifier
            .fillMaxWidth()
            .background(FondoSecundario)
            .border(1.dp, BordoSutil)
            .padding(horizontal = 12.dp, vertical = 8.dp),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.SpaceBetween
    ) {
        // ── Botón power ───────────────────────────────────────────────────────
        BotонPower(activo = motorActivo, onClick = onToggleMotor)

        Spacer(Modifier.width(12.dp))

        // ── VU meter analóxico ────────────────────────────────────────────────
        VuMeter(
            nivel = nivelVU,
            modifier = Modifier
                .size(width = 80.dp, height = 56.dp)
        )

        Spacer(Modifier.weight(1f))

        // ── Iconas de acción ──────────────────────────────────────────────────
        Row(
            horizontalArrangement = Arrangement.spacedBy(8.dp),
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
            .size(44.dp)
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

    Canvas(modifier = modifier) {
        val cx = size.width / 2f
        val cy = size.height * 0.85f
        val radio = size.width * 0.45f

        // Fondo do semicírculo
        drawArc(
            color      = VuFondo,
            startAngle = 180f,
            sweepAngle = 180f,
            useCenter  = false,
            style      = Stroke(width = radio * 0.28f)
        )

        // Escala de cor: verde → ámbar → vermello
        drawArc(
            color      = AcentoPrimario.copy(alpha = 0.6f),
            startAngle = 180f,
            sweepAngle = 180f * nivelAnimado,
            useCenter  = false,
            style      = Stroke(width = radio * 0.22f)
        )

        // Bordo exterior
        drawArc(
            color      = VuBordo,
            startAngle = 180f,
            sweepAngle = 180f,
            useCenter  = false,
            style      = Stroke(width = 2f)
        )

        // Agulla analóxica
        val angulo = Math.toRadians((180 + 180f * nivelAnimado).toDouble())
        val lonxAgulla = radio * 0.75f
        val puntaX = cx + cos(angulo).toFloat() * lonxAgulla
        val puntaY = cy + sin(angulo).toFloat() * lonxAgulla

        drawLine(
            color  = AcentoBrillante,
            start  = Offset(cx, cy),
            end    = Offset(puntaX, puntaY),
            strokeWidth = 2.5f,
            cap    = StrokeCap.Round
        )

        // Centro da agulla
        drawCircle(color = AcentoPrimario, radius = 4f, center = Offset(cx, cy))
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

    Column(
        horizontalAlignment = Alignment.CenterHorizontally,
        modifier = Modifier
            .clip(RoundedCornerShape(4.dp))
            .clickable(onClick = onClick)
            .padding(horizontal = 6.dp, vertical = 4.dp)
    ) {
        Text(
            text  = emoji,
            color = cor,
            style = TipografiaApp.bodyMedium.copy(
                fontSize = androidx.compose.ui.unit.TextUnit(
                    18f, androidx.compose.ui.unit.TextUnitType.Sp
                )
            )
        )
        Text(
            text  = etiqueta.uppercase(),
            color = cor,
            style = TipografiaApp.labelMedium
        )
    }
}
