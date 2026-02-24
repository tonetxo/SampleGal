package com.samplegal.ui

import androidx.compose.foundation.background
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.Text
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp
import com.samplegal.MotorAudioNativo
import com.samplegal.ui.tema.*
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.delay
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext

/**
 * PantallaSampler: layout vertical principal da aplicación.
 *
 * Estrutura (de arriba a abaixo):
 *  1. Título «SampleGal» en GALICIADIARIO1922
 *  2. Barra superior — power, VU meter, iconas de acción
 *  3. Visor de onda central — forma de onda, marcadores de bucle, zoom/pan
 *  4. Selector de forma de onda — 5 botóns
 *  5. Teclado musical — piano multitouch
 */
@Composable
fun PantallaSampler(
    modifier: Modifier = Modifier
) {
    val contexto = LocalContext.current
    val coroutineScope = rememberCoroutineScope()
    // ── Estado da UI ──────────────────────────────────────────────────────────
    var motorActivo   by remember { mutableStateOf(false) }
    var estaGravando  by remember { mutableStateOf(false) }
    var nivelVU       by remember { mutableStateOf(0f) }
    var ondaActiva    by remember { mutableStateOf(TipoOnda.SERRA) }
    var datosMostra   by remember { mutableStateOf<FloatArray?>(null) }
    var inicioBucle   by remember { mutableStateOf(0.1f) }
    var finBucle      by remember { mutableStateOf(0.9f) }

    // Actualizar VU meter cada ~50ms mentres o motor está activo
    LaunchedEffect(motorActivo) {
        while (motorActivo) {
            nivelVU = MotorAudioNativo.nivelVU()
            delay(50L)
        }
        nivelVU = 0f
    }

    // Lanzador para abrir ficheiros de audio e decodificalos a PCM
    val abrirFicheiro = androidx.activity.compose.rememberLauncherForActivityResult(
        androidx.activity.result.contract.ActivityResultContracts.OpenDocument()
    ) { uri ->
        uri?.let { unUri ->
            coroutineScope.launch {
                val datosPcm = withContext(Dispatchers.IO) {
                    com.samplegal.ficheiros.DecodificadorAudio.decodificar(contexto, unUri)
                }
                if (datosPcm != null) {
                    MotorAudioNativo.cargarMostraPCM(datosPcm)
                    datosMostra = datosPcm
                    ondaActiva = TipoOnda.MOSTRA
                    MotorAudioNativo.definirFormaOnda(4)
                }
            }
        }
    }

    Column(
        modifier = modifier
            .fillMaxSize()
            .background(FondoPrincipal)
            .systemBarsPadding()
    ) {
        // ── 1. Título ─────────────────────────────────────────────────────────
        Text(
            text      = "SampleGal",
            style     = TipografiaApp.displayLarge,
            color     = AcentoPrimario,
            textAlign = TextAlign.Center,
            modifier  = Modifier
                .fillMaxWidth()
                .padding(vertical = 8.dp)
        )

        // ── 2. Barra superior ─────────────────────────────────────────────────
        BarraSuperior(
            motorActivo       = motorActivo,
            nivelVU           = nivelVU,
            estaGravando      = estaGravando,
            onToggleMotor     = {
                if (motorActivo) {
                    MotorAudioNativo.liberar()
                    motorActivo = false
                } else {
                    MotorAudioNativo.inicializar()
                    motorActivo = true
                }
            },
            onCortar          = {
                // Cortar: gardar rexión seleccionada como nova mostra
                // (implementar máis adiante)
            },
            onToggleGravacion = {
                if (estaGravando) {
                    MotorAudioNativo.deterGravacion()
                    estaGravando = false
                    // Obter os datos gravados para o visor
                    datosMostra = MotorAudioNativo.obterDatosMostra()
                } else {
                    MotorAudioNativo.iniciarGravacion()
                    estaGravando = true
                }
            },
            onAbrirFicheiro   = {
                abrirFicheiro.launch(arrayOf("audio/*"))
            },
            onReproducir      = {
                if (motorActivo) MotorAudioNativo.reproducirNota(60)
            }
        )

        // ── 3. Visor de onda ──────────────────────────────────────────────────
        VisorOnda(
            datosMostra   = datosMostra,
            inicioBucle   = inicioBucle,
            finBucle      = finBucle,
            onInicioBucle = { inicioBucle = it },
            onFinBucle    = { finBucle    = it },
            modifier      = Modifier
                .fillMaxWidth()
                .padding(horizontal = 12.dp, vertical = 8.dp)
        )

        Spacer(Modifier.weight(1f))

        // ── 4. Selector de forma de onda ──────────────────────────────────────
        SelectorOnda(
            ondaActiva    = ondaActiva,
            onSeleccionar = { onda ->
                ondaActiva = onda
                MotorAudioNativo.definirFormaOnda(onda.indice)
            },
            modifier = Modifier.padding(horizontal = 12.dp, vertical = 4.dp)
        )

        // ── 5. Teclado musical ────────────────────────────────────────────────
        TecladoMusical(
            onNotaActivada    = { nota ->
                if (motorActivo) MotorAudioNativo.reproducirNota(nota)
            },
            onNotaDesactivada = { nota ->
                if (motorActivo) MotorAudioNativo.deterNota(nota)
            },
            modifier = Modifier.fillMaxWidth()
        )
    }
}
