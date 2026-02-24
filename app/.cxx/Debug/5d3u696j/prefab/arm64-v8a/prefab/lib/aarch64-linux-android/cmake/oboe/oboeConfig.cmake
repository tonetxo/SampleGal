if(NOT TARGET oboe::oboe)
add_library(oboe::oboe SHARED IMPORTED)
set_target_properties(oboe::oboe PROPERTIES
    IMPORTED_LOCATION "/home/tonetxo/.gradle/caches/9.2.1/transforms/ed4638dc87733fccbd419e66d7651e8f/transformed/oboe-1.9.3/prefab/modules/oboe/libs/android.arm64-v8a/liboboe.so"
    INTERFACE_INCLUDE_DIRECTORIES "/home/tonetxo/.gradle/caches/9.2.1/transforms/ed4638dc87733fccbd419e66d7651e8f/transformed/oboe-1.9.3/prefab/modules/oboe/include"
    INTERFACE_LINK_LIBRARIES ""
)
endif()

