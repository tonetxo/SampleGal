package com.samplegal

import android.Manifest
import android.content.pm.PackageManager
import android.net.Uri
import android.os.Bundle
import androidx.activity.ComponentActivity
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.runtime.*
import androidx.core.content.ContextCompat
import androidx.compose.ui.platform.LocalContext
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import kotlinx.coroutines.Dispatchers
import com.samplegal.ui.PantallaSampler
import com.samplegal.ui.tema.TemaVintage

/**
 * Actividade principal de SampleGal.
 *
 * Responsabilidades:
 * - Solicitar permisos de micrófono e almacenamento
 * - Configurar o contido Compose co tema vintage
 * - Xestionar o ciclo de vida do motor de audio
 */
class MainActivity : ComponentActivity() {

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        enableEdgeToEdge()

        setContent {
            TemaVintage {
                AppConPermisos()
            }
        }
    }

    override fun onDestroy() {
        super.onDestroy()
        // Asegurar que liberamos o motor ao pechar
        MotorAudioNativo.liberar()
    }
}

@Composable
private fun AppConPermisos() {
    val contexto = LocalContext.current

    // Lanzador para solicitar permiso de micrófono
    val solicitarPermiso = rememberLauncherForActivityResult(
        ActivityResultContracts.RequestPermission()
    ) { concedido ->
        if (concedido) {
            MotorAudioNativo.inicializar()
        }
    }

    LaunchedEffect(Unit) {
        val permisoAudio = ContextCompat.checkSelfPermission(
            contexto,
            Manifest.permission.RECORD_AUDIO
        )
        if (permisoAudio != PackageManager.PERMISSION_GRANTED) {
            solicitarPermiso.launch(Manifest.permission.RECORD_AUDIO)
        }
    }

    PantallaSampler()
}
