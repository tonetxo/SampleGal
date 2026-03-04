package com.samplegal.ui

import androidx.compose.animation.core.*
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.*
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.Text
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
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
    nivelVU:           () -> Float,
    estaGravando:      Boolean,
    onToggleMotor:     () -> Unit,
    onCortar:          () -> Unit,
    onToggleGravacion: () -> Unit,
    onToggleGravacionSaida: () -> Unit = {},
    estaGravandoSaida: Boolean = false,
    onAbrirFicheiro:   () -> Unit,
    onReproducir:      () -> Unit,
    estaReproducindo:  Boolean = false,
    estaDecodificando: Boolean = false,
    hasFileLoaded:     Boolean = false,
    modifier:          Modifier = Modifier
) {
    // Animación de parpadeo para o botón REC
    val infiniteTransition = rememberInfiniteTransition(label = "blink")
    val recAlpha by infiniteTransition.animateFloat(
        initialValue = 1f,
        targetValue = 0.3f,
        animationSpec = infiniteRepeatable(
            animation = tween(500),
            repeatMode = RepeatMode.Reverse
        ),
        label = "alpha"
    )

    Row(
        modifier = modifier
            .fillMaxWidth()
            .padding(horizontal = 8.dp, vertical = 4.dp),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.SpaceBetween
    ) {
        // ── Botón power ───────────────────────────────────────────────────────
        Box(
            contentAlignment = Alignment.Center,
            modifier = Modifier
                .size(44.dp)
                .background(
                    if (motorActivo) AcentoPrimario else FondoTarxeta,
                    shape = RoundedCornerShape(8.dp)
                )
                .clip(RoundedCornerShape(8.dp))
                .clickable(onClick = onToggleMotor)
        ) {
            Icon(
                imageVector = Icons.Default.PowerSettingsNew,
                contentDescription = "Power",
                tint = if (motorActivo) Color.Black else TextoDesactivado
            )
        }

        Spacer(Modifier.width(8.dp))

        // ── VU meter analóxico ────────────────────────────────────────────────
        VuMeter(
            nivel = nivelVU,
            modifier = Modifier
                .weight(1f)
                .height(48.dp)
                .padding(horizontal = 4.dp)
        )

        Spacer(Modifier.width(8.dp))

        // ── Iconas de acción ──────────────────────────────────────────────────
        Row(
            horizontalArrangement = Arrangement.spacedBy(6.dp),
            verticalAlignment     = Alignment.CenterVertically
        ) {
            // CORTAR
            Box(
                contentAlignment = Alignment.Center,
                modifier = Modifier
                    .size(36.dp)
                    .clip(RoundedCornerShape(4.dp))
                    .clickable(enabled = motorActivo && hasFileLoaded, onClick = onCortar)
            ) {
                Icon(
                    imageVector = Icons.Default.ContentCut,
                    contentDescription = "Cortar",
                    tint = if (motorActivo && hasFileLoaded) TextoPrimario else TextoDesactivado,
                    modifier = Modifier.size(20.dp)
                )
            }

            // REC (MIC)
            Box(
                contentAlignment = Alignment.Center,
                modifier = Modifier
                    .size(36.dp)
                    .graphicsLayer(alpha = if (estaGravando) recAlpha else 1f)
                    .background(
                        if (estaGravando) Alerta.copy(alpha = 0.3f) else Color.Transparent,
                        shape = RoundedCornerShape(4.dp)
                    )
                    .clip(RoundedCornerShape(4.dp))
                    .clickable(onClick = onToggleGravacion)
            ) {
                Icon(
                    imageVector = if (estaGravando) Icons.Default.Stop else Icons.Default.Mic,
                    contentDescription = "Gravar Mic",
                    tint = if (estaGravando) Alerta else TextoSecundario 
                )
            }

            // REC OUT (RENDER)
            Box(
                contentAlignment = Alignment.Center,
                modifier = Modifier
                    .size(36.dp)
                    .graphicsLayer(alpha = if (estaGravandoSaida) recAlpha else 1f)
                    .clip(RoundedCornerShape(8.dp))
                    .background(
                        if (estaGravandoSaida) AcentoBrillante.copy(alpha = 0.3f) else Color.Transparent,
                        RoundedCornerShape(8.dp)
                    )
                    .border(
                        1.dp,
                        if (estaGravandoSaida) AcentoBrillante else Color.Transparent,
                        RoundedCornerShape(8.dp)
                    )
                    .clickable(onClick = onToggleGravacionSaida)
                    .padding(8.dp)
            ) {
                Icon(
                    imageVector = if (estaGravandoSaida) Icons.Default.Stop else Icons.Default.RadioButtonChecked,
                    contentDescription = "Gravación Saída",
                    tint = if (estaGravandoSaida) AcentoBrillante else TextoSecundario
                )
            }

            // LOAD
            Box(
                contentAlignment = Alignment.Center,
                modifier = Modifier
                    .size(36.dp)
                    .clip(RoundedCornerShape(4.dp))
                    .clickable(onClick = onAbrirFicheiro)
            ) {
                if (estaDecodificando) {
                    CircularProgressIndicator(
                        modifier = Modifier.size(20.dp),
                        strokeWidth = 2.dp,
                        color = AcentoPrimario
                    )
                } else {
                    Icon(
                        imageVector = Icons.Default.FolderOpen,
                        contentDescription = "Cargar",
                        tint = if (hasFileLoaded) AcentoPrimario else TextoSecundario
                    )
                }
            }

            // PLAY/STOP
            Box(
                contentAlignment = Alignment.Center,
                modifier = Modifier
                    .size(36.dp)
                    .clip(RoundedCornerShape(4.dp))
                    .clickable(enabled = motorActivo, onClick = onReproducir)
            ) {
                Icon(
                    imageVector = if (estaReproducindo) Icons.Default.Stop else Icons.Default.PlayArrow,
                    contentDescription = if (estaReproducindo) "Deter" else "Reproducir",
                    tint = if (motorActivo) AcentoPrimario else TextoDesactivado
                )
            }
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
private fun VuMeter(nivel: () -> Float, modifier: Modifier = Modifier) {
    val nivelAnimado by animateFloatAsState(
        targetValue  = nivel(),
        animationSpec = spring(dampingRatio = 0.6f, stiffness = 80f),
        label        = "vu_meter"
    )

    Canvas(
        modifier = modifier
            .clip(RoundedCornerShape(6.dp))
            .background(DarkWood)
            .border(1.5.dp, BronzeGold, RoundedCornerShape(6.dp))
    ) {
        val centerX = size.width / 2
        val centerY = size.height * 0.9f
        val radius = size.height * 0.85f
        
        // Arco do medidor
        drawArc(
            color = BronzeGold.copy(alpha = 0.6f),
            startAngle = 180f,
            sweepAngle = 180f,
            useCenter = false,
            topLeft = Offset(centerX - radius, centerY - radius),
            size = Size(radius * 2, radius * 2),
            style = Stroke(width = 3f)
        )
        
        // Marcas do medidor
        for (i in 0..10) {
            val angle = Math.toRadians((180 + i * 18).toDouble())
            val startR = radius * 0.85f
            val endR = radius * 0.95f
            
            drawLine(
                color = if (i > 7) RustyRed else BronzeGold,
                start = Offset(
                    centerX + (startR * cos(angle)).toFloat(),
                    centerY + (startR * sin(angle)).toFloat()
                ),
                end = Offset(
                    centerX + (endR * cos(angle)).toFloat(),
                    centerY + (endR * sin(angle)).toFloat()
                ),
                strokeWidth = 2f
            )
        }
        
        // Agulla (escala pseudo-logarítmica para maior sensibilidade visual)
        val rawLevel = nivelAnimado.coerceIn(0f, 1f)
        val actualLevel = sqrt(rawLevel)
        val needleAngle = Math.toRadians((180 + actualLevel * 180).toDouble())
        val needleLength = radius * 0.95f
        
        drawLine(
            color = GlowAmber,
            start = Offset(centerX, centerY),
            end = Offset(
                centerX + (needleLength * cos(needleAngle)).toFloat(),
                centerY + (needleLength * sin(needleAngle)).toFloat()
            ),
            strokeWidth = 3f,
            cap = StrokeCap.Round
        )
        
        // Centro da agulla
        drawCircle(
            color = DarkBronze,
            radius = 8f,
            center = Offset(centerX, centerY)
        )
        drawCircle(
            color = BronzeGold,
            radius = 3f,
            center = Offset(centerX, centerY)
        )
    }
}


