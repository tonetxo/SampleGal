cmake_minimum_required(VERSION 3.22.1)
project(samplegalaudio)

# Estándar C++17
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Buscar Oboe (incluído via prefab no build.gradle.kts)
find_package(oboe REQUIRED CONFIG)

# Incluír GoogleTest para unit testing
include(FetchContent)
FetchContent_Declare(
  googletest
  URL https://github.com/google/googletest/archive/release-1.12.1.zip
)
# For Windows: Prevent overriding the parent project's compiler/linker settings
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

# Fontes de KissFFT
file(GLOB KISSFFT_SRC
    "libs/kissfft/kiss_fft.c"
    "libs/kissfft/kiss_fftr.c"
)

# Fontes de RubberBand Library (motores R2/Faster e R3/Finer)
file(GLOB RUBBERBAND_SRC
    "libs/rubberband/src/RubberBandStretcher.cpp"
    "libs/rubberband/src/RubberBandLiveShifter.cpp"
    "libs/rubberband/src/rubberband-c.cpp"
    "libs/rubberband/src/common/*.cpp"
    "libs/rubberband/src/faster/*.cpp"
    "libs/rubberband/src/finer/*.cpp"
)

# Biblioteca nativa do SampleGal
add_library(
    samplegalaudio
    SHARED
    motor_audio.h
    motor_audio.cpp
    voz_sampler.h
    voz_sampler.cpp
    voice_pool.h
    voice_pool.cpp
    envelope.h
    envelope.cpp
    efectos.h
    gravacion.h
    gravacion.cpp
    time_stretcher.h
    time_stretcher.cpp
    ponte_jni.cpp
    ${KISSFFT_SRC}
    ${RUBBERBAND_SRC}
)

target_compile_definitions(samplegalaudio PRIVATE
    HAVE_KISSFFT
    USE_PTHREADS
    NO_EXCEPTIONS
    NO_STD_MUTEX
    USE_BQRESAMPLER
)

# Cabeceiras
target_include_directories(samplegalaudio PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/kissfft
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/rubberband
)

# Ligar con Oboe, log e bibliotecas de audio de Android
target_link_libraries(
    samplegalaudio
    oboe::oboe
    android
    log
    OpenSLES
)

# --- Test Executable ---
add_executable(
    samplegal_test
    test_voz_sampler.cpp
    voz_sampler.cpp
    voice_pool.cpp
    envelope.cpp
    time_stretcher.cpp
    ${KISSFFT_SRC}
    ${RUBBERBAND_SRC}
)

target_compile_definitions(samplegal_test PRIVATE
    HAVE_KISSFFT
    USE_PTHREADS
    NO_EXCEPTIONS
    NO_STD_MUTEX
    USE_BQRESAMPLER
)

target_include_directories(samplegal_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/kissfft
    ${CMAKE_CURRENT_SOURCE_DIR}/libs/rubberband
)

target_link_libraries(samplegal_test GTest::gtest_main)
