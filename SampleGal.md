# Guía de Implementación: SampleGal, sampler de Audio Profesional para Android (Galego)

Este documento detalla as especificacións técnicas para desenvolver un sampler de audio nativo utilizando **Oboe (C++)** e **Kotlin**, con interface e comentarios integramente en galego.

## 1. Arquitectura do Sistema
* **Motor de Audio (C++):** Baseado en Oboe. Debe xestionar as voces e o procesamento de sinal (DSP).
* **Interface (Kotlin/Compose):** Deseñada con textos en galego (ex: "Gravar", "Reproducir", "Cargar").
* **Ponte JNI:** Comunicación para enviar comandos desde a UI ao motor nativo.

## 2. Requisitos Técnicos en Galego

### A. Motor de Audio (Comentarios en C++)
* **Gravación (`Gravacion`):** Implementar un buffer para capturar clips.
    * *Comentario:* `// Inicializar o fluxo de entrada para gravar a mostra`.
* **Bucle e Crossfade (`Bucle`):** * Definir puntos `inicio_bucle` e `fin_bucle`.
    * Aplicar un fundido cruzado (`crossfade`) para evitar clics.
* **Axuste de tempo (`Timestretching`):** Opción para cambiar a duración sen alterar o ton (pitch).

### B. Interface de Usuario (Jetpack Compose)
* **Visualizador de Onda (`VisorOnda`):** * Xestos: `Beliscar` para zoom, `Arrastrar` para desprazamento (pan) e botón `Axustar` (fit).
* **Teclado en pantalla:** Un piano interactivo onde cada tecla activa unha nota do sampler.
* **Menús:** * `Gardar mostra`
    * `Abrir ficheiro`

### C. Xestión de ficheiros
* Uso de `Storage Access Framework` para navegar polas carpetas do móbil e seleccionar audios en galego.

## 3. Exemplo de Estrutura de Código (Kotlin)

```kotlin
/**
 * Clase principal que xestiona a interface do Sampler.
 */
@Composable
fun PantallaSampler() {
    Column {
        Text(text = "Visualizador de Mostra")
        // Compoñente do visor de onda con Zoom e Pan
        VisorOnda(
            onZoomChange = { /* Lóxica de zoom */ },
            onAxustar = { /* Lóxica de fit */ }
        )
        
        Row {
            Button(onClick = { /* Gravar */ }) { Text("Gravar") }
            Button(onClick = { /* Parar */ }) { Text("Deter") }
        }
        
        TecladoMusical(onNotaPulsada = { nota -> 
            // Enviar nota ao motor C++
        })
    }
}
