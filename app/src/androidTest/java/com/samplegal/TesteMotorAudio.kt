package com.samplegal

import androidx.test.ext.junit.runners.AndroidJUnit4
import org.junit.After
import org.junit.Assert.*
import org.junit.Before
import org.junit.Test
import org.junit.runner.RunWith

/**
 * Test instrumentado para verificar o comportamento do motor de audio.
 * Execútase nun dispositivo real ou emulador.
 */
@RunWith(AndroidJUnit4::class)
class TesteMotorAudio {

    @Before
    fun setUp() {
        // Asegurar que o motor está limpo antes de cada test
        MotorAudioNativo.liberar()
    }

    @After
    fun tearDown() {
        MotorAudioNativo.liberar()
    }

    @Test
    fun testGravacionNoPrimeiroIntento() {
        // 1. Inicializar o motor
        MotorAudioNativo.inicializar()

        // 2. Tentar gravar inmediatamente (aquí é onde soe fallar segundo o usuario)
        MotorAudioNativo.iniciarGravacion()
        
        // Agardar un pouco para que capte algo de silencio/ruído
        Thread.sleep(1000)

        // 3. Deter a gravación
        MotorAudioNativo.deterGravacion()

        // 4. Verificar se a agulla do VU se moveu ou se hai datos
        // (nivelVU() devolve o nivel da gravación se está activo)
        // Pero o máis seguro é comprobar se a mostra resultante non está baleira
        val datos = MotorAudioNativo.obterDatosMostra()

        assertNotNull("A mostra non debería ser nula despois da gravación", datos)
        assertTrue("A mostra debería ter unha lonxitude maior que cero (" + (datos?.size ?: 0) + ")", 
            (datos?.size ?: 0) > 0)
    }

    @Test
    fun testCicloVidaMotor() {
        MotorAudioNativo.inicializar()
        // Podes comprobar se nivelVU devolve algo coherente (probablemente 0 se non hai nada soando)
        val vu = MotorAudioNativo.nivelVU()
        assertTrue("O VU meter debería estar en rango", vu in 0f..1f)
        MotorAudioNativo.liberar()
    }
}
