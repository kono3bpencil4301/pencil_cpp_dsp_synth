cmake_minimum_required(VERSION 3.20)

project(pencil_mini_audio_lab LANGUAGES CXX)

if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW)
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
FetchContent_Declare(
    nlohmann_json
    URL https://github.com/nlohmann/json/releases/download/v3.12.0/json.tar.xz
)
FetchContent_MakeAvailable(nlohmann_json)

add_executable(main
    src/main.cpp
    src/audio/wav_and_pcm.cpp
    src/synth_renderer.cpp
    src/config/config_manager.cpp
    src/midi/midi_file_reader.cpp
    src/midi/midi_json_writer.cpp)
target_include_directories(main PRIVATE
    src src/audio src/config src/filters src/midi src/synth)
target_compile_definitions(main PRIVATE
    PENCIL_SOURCE_CONFIG_DIR="${CMAKE_CURRENT_SOURCE_DIR}/config"
    PENCIL_GENERATED_CONFIG_DIR="${CMAKE_CURRENT_BINARY_DIR}/config"
    PENCIL_OUTPUT_DIR="${CMAKE_CURRENT_BINARY_DIR}/output")
target_link_libraries(main PRIVATE nlohmann_json::nlohmann_json)

add_library(pencil_audio_core STATIC
    src/engine/audio_engine.cpp
    src/midi/midi_event_dispatch.cpp
    src/midi/midi_sequencer.cpp
    src/midi/midi_tempo_map.cpp
    src/synth/realtime_synth.cpp
    src/synth/synth_preset.cpp)
target_include_directories(pencil_audio_core PUBLIC
    src
    src/filters
    src/synth)
target_compile_features(pencil_audio_core PUBLIC cxx_std_17)

if(MSVC)
    target_compile_options(main PRIVATE /utf-8)
    target_compile_options(pencil_audio_core PRIVATE /utf-8)
endif()

include(CTest)
if(BUILD_TESTING)
    find_package(Threads REQUIRED)

    add_executable(biquad_test tests/biquad_test.cpp)
    target_include_directories(biquad_test PRIVATE src src/filters src/synth)
    add_test(NAME biquad_test COMMAND biquad_test)

    add_executable(midi_file_reader_test
        tests/midi_file_reader_test.cpp
        src/midi/midi_file_reader.cpp
        src/midi/midi_json_writer.cpp
        src/config/config_manager.cpp)
    target_include_directories(midi_file_reader_test PRIVATE
        src src/audio src/config src/filters src/midi src/synth)
    target_link_libraries(midi_file_reader_test PRIVATE
        nlohmann_json::nlohmann_json)
    add_test(NAME midi_file_reader_test COMMAND midi_file_reader_test)

    add_executable(voice_test tests/voice_test.cpp)
    target_include_directories(voice_test PRIVATE
        src src/filters src/synth)
    add_test(NAME voice_test COMMAND voice_test)

    add_executable(wavetable_test tests/wavetable_test.cpp)
    target_include_directories(wavetable_test PRIVATE
        src src/filters src/synth)
    add_test(NAME wavetable_test COMMAND wavetable_test)

    add_executable(wavetable_benchmark tests/wavetable_benchmark.cpp)
    target_include_directories(wavetable_benchmark PRIVATE
        src src/filters src/synth)
    target_link_libraries(wavetable_benchmark PRIVATE pencil_audio_core)

    add_executable(parameter_smoother_test
        tests/parameter_smoother_test.cpp)
    target_include_directories(parameter_smoother_test PRIVATE src)
    add_test(NAME parameter_smoother_test COMMAND parameter_smoother_test)

    add_executable(preset_test
        tests/preset_test.cpp
        src/config/preset_loader.cpp)
    target_include_directories(preset_test PRIVATE src)
    target_compile_definitions(preset_test PRIVATE
        PRESET_DIRECTORY="${CMAKE_CURRENT_SOURCE_DIR}/config/presets")
    target_link_libraries(preset_test PRIVATE
        pencil_audio_core
        nlohmann_json::nlohmann_json)
    add_test(NAME preset_test COMMAND preset_test)

    add_executable(voice_allocator_test
        tests/voice_allocator_test.cpp)
    target_include_directories(voice_allocator_test PRIVATE
        src src/filters src/synth)
    add_test(NAME voice_allocator_test COMMAND voice_allocator_test)

    add_executable(engine_command_test
        tests/engine_command_test.cpp)
    target_include_directories(engine_command_test PRIVATE src)
    add_test(NAME engine_command_test COMMAND engine_command_test)

    add_executable(transport_test tests/transport_test.cpp)
    target_include_directories(transport_test PRIVATE src)
    add_test(NAME transport_test COMMAND transport_test)

    add_executable(audio_engine_test tests/audio_engine_test.cpp)
    target_link_libraries(audio_engine_test PRIVATE pencil_audio_core)
    add_test(NAME audio_engine_test COMMAND audio_engine_test)

    add_executable(realtime_synth_test tests/realtime_synth_test.cpp)
    target_link_libraries(realtime_synth_test PRIVATE pencil_audio_core)
    add_test(NAME realtime_synth_test COMMAND realtime_synth_test)

    add_executable(spsc_ring_buffer_test
        tests/spsc_ring_buffer_test.cpp)
    target_include_directories(spsc_ring_buffer_test PRIVATE src)
    target_link_libraries(spsc_ring_buffer_test PRIVATE Threads::Threads)
    add_test(NAME spsc_ring_buffer_test COMMAND spsc_ring_buffer_test)
    set_tests_properties(spsc_ring_buffer_test PROPERTIES TIMEOUT 30)

    add_executable(midi_tempo_map_test tests/midi_tempo_map_test.cpp)
    target_link_libraries(midi_tempo_map_test PRIVATE pencil_audio_core)
    add_test(NAME midi_tempo_map_test COMMAND midi_tempo_map_test)

    add_executable(midi_event_test tests/midi_event_test.cpp)
    target_include_directories(midi_event_test PRIVATE src)
    add_test(NAME midi_event_test COMMAND midi_event_test)

    add_executable(midi_sequencer_test tests/midi_sequencer_test.cpp)
    target_link_libraries(midi_sequencer_test PRIVATE pencil_audio_core)
    add_test(NAME midi_sequencer_test COMMAND midi_sequencer_test)

    if(WIN32)
        add_executable(wasapi_playback_test
            tests/wasapi_playback_test.cpp)
        target_link_libraries(wasapi_playback_test PRIVATE ole32 uuid)

        add_executable(wasapi_test
            tests/wasapi_test.cpp
            src/audio/wasapi_device.cpp)
        target_include_directories(wasapi_test PRIVATE
            src src/audio src/filters src/synth)
        target_link_libraries(wasapi_test PRIVATE ole32 uuid)

        if(MINGW)
            target_compile_definitions(
                wasapi_playback_test PRIVATE INITGUID)
            target_compile_definitions(wasapi_test PRIVATE INITGUID)
        endif()
        if(MSVC)
            target_compile_options(wasapi_playback_test PRIVATE /utf-8)
            target_compile_options(wasapi_test PRIVATE /utf-8)
        endif()
    endif()
endif()

if(WIN32)
    find_package(Threads REQUIRED)

    add_library(pencil_audio_windows STATIC
        src/audio/wasapi_device.cpp
        src/midi/midi_input_winmm.cpp)
    target_include_directories(pencil_audio_windows PUBLIC src)
    target_compile_features(pencil_audio_windows PUBLIC cxx_std_17)
    target_compile_definitions(pencil_audio_windows PUBLIC NOMINMAX)
    target_link_libraries(pencil_audio_windows PUBLIC
        ole32 uuid winmm Threads::Threads)
    if(MINGW)
        target_compile_definitions(pencil_audio_windows PRIVATE INITGUID)
    endif()

    add_executable(realtime_synth
        src/realtime_main.cpp
        src/config/config_manager.cpp
        src/config/preset_loader.cpp
        src/midi/midi_file_reader.cpp)
    target_include_directories(realtime_synth PRIVATE src)
    target_compile_definitions(realtime_synth PRIVATE NOMINMAX)
    target_link_libraries(realtime_synth PRIVATE
        pencil_audio_core
        pencil_audio_windows
        nlohmann_json::nlohmann_json)

    if(BUILD_TESTING)
        add_test(NAME realtime_synth_help COMMAND realtime_synth --help)
    endif()

    if(MINGW)
        target_compile_definitions(realtime_synth PRIVATE INITGUID)
    endif()
    if(MSVC)
        target_compile_options(realtime_synth PRIVATE /utf-8)
    endif()
endif()
