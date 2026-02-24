cmake_minimum_required(VERSION 3.22.1)
project(samplegalaudio)

# Estándar C++17
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Buscar Oboe (incluído via prefab no build.gradle.kts)
find_package(oboe REQUIRED CONFIG)

# Biblioteca nativa do SampleGal
add_library(
    samplegalaudio
    SHARED
    motor_audio.cpp
    voz_sampler.cpp
    gravacion.cpp
    timestretch.cpp
    ponte_jni.cpp
)

# Cabeceiras
target_include_directories(samplegalaudio PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
)

# Ligar con Oboe, log e bibliotecas de audio de Android
target_link_libraries(
    samplegalaudio
    oboe::oboe
    android
    log
    OpenSLES
)
