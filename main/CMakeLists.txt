cmake_minimum_required(VERSION 3.20)

project(pencil_mini_audio_lab)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_executable(main
    src/main.cpp
    src/audio/wav_and_pcm.cpp
    src/synth_renderer.cpp
    src/config/config_manager.cpp
    src/midi/midi_file_reader.cpp
    src/midi/midi_json_writer.cpp)
target_include_directories(main PRIVATE
    src src/audio src/config src/filters src/midi src/synth)

if(MSVC)
    target_compile_options(main PRIVATE /utf-8)
endif()

include(FetchContent)

FetchContent_Declare(
    nlohmann_json
    URL https://github.com/nlohmann/json/releases/download/v3.12.0/json.tar.xz
)

FetchContent_MakeAvailable(nlohmann_json)

target_link_libraries(main nlohmann_json::nlohmann_json)

include(CTest)
if(BUILD_TESTING)
    find_package(Threads REQUIRED)

    add_executable(biquad_test tests/biquad_test.cpp)
    target_include_directories(biquad_test PRIVATE
        src src/filters src/synth)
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

    add_executable(wavetable_test
        tests/wavetable_test.cpp
    )
    target_include_directories(wavetable_test PRIVATE
        src
        src/synth
        src/filters
    )
    add_test(
        NAME wavetable_test
        COMMAND wavetable_test
    )

    add_executable(wavetable_benchmark
        tests/wavetable_benchmark.cpp
    )
    target_include_directories(wavetable_benchmark PRIVATE
        src
        src/synth
        src/filters
    )

    add_executable(realtime_synth_test
        tests/realtime_synth_test.cpp
        src/synth/realtime_synth.cpp
    )
    target_include_directories(realtime_synth_test PRIVATE
        src
        src/synth
        src/filters
    )
    add_test(
        NAME realtime_synth_test
        COMMAND realtime_synth_test
    )

    add_executable(spsc_ring_buffer_test
        tests/spsc_ring_buffer_test.cpp
    )
    target_include_directories(
        spsc_ring_buffer_test PRIVATE
        src
    )
    target_link_libraries(
        spsc_ring_buffer_test PRIVATE
        Threads::Threads
    )
    add_test(
        NAME spsc_ring_buffer_test
        COMMAND spsc_ring_buffer_test
    )
    set_tests_properties(
        spsc_ring_buffer_test
        PROPERTIES TIMEOUT 30
    )

    add_executable(midi_tempo_map_test
        tests/midi_tempo_map_test.cpp
        src/midi/midi_tempo_map.cpp
    )
    target_include_directories(midi_tempo_map_test PRIVATE src)
    add_test(
        NAME midi_tempo_map_test
        COMMAND midi_tempo_map_test
    )

    add_executable(midi_event_test
        tests/midi_event_test.cpp
    )
    target_include_directories(midi_event_test PRIVATE src)
    add_test(
        NAME midi_event_test
        COMMAND midi_event_test
    )

    add_executable(midi_sequencer_test
        tests/midi_sequencer_test.cpp
        src/midi/midi_sequencer.cpp
        src/midi/midi_tempo_map.cpp
        src/midi/midi_event_dispatch.cpp
        src/synth/realtime_synth.cpp
    )
    target_include_directories(midi_sequencer_test PRIVATE
        src src/filters src/synth src/midi)
    add_test(
        NAME midi_sequencer_test
        COMMAND midi_sequencer_test
    )

# Windows WASAPI playback test
if(WIN32)
    add_executable(wasapi_playback_test
        tests/wasapi_playback_test.cpp
    )

    target_link_libraries(wasapi_playback_test PRIVATE
        ole32
        uuid
    )

    if(MSVC)
        target_compile_options(
            wasapi_playback_test PRIVATE /utf-8
        )
    endif()

    add_executable(wasapi_test
        tests/wasapi_test.cpp
        src/audio/wasapi_device.cpp
    )

    target_compile_features(wasapi_test PRIVATE cxx_std_17)

    target_include_directories(wasapi_test PRIVATE
        src
        src/audio
        src/filters
    )

    target_link_libraries(wasapi_test PRIVATE
        ole32
        uuid
    )

    if(MINGW)
        target_compile_definitions(wasapi_test PRIVATE INITGUID)
    endif()
endif()
endif()

if(WIN32)

    find_package(Threads REQUIRED)

    add_executable(realtime_synth
        src/realtime_main.cpp
        src/synth/realtime_synth.cpp
        src/audio/wasapi_device.cpp
        src/midi/midi_file_reader.cpp
        src/midi/midi_tempo_map.cpp
        src/midi/midi_sequencer.cpp
        src/midi/midi_event_dispatch.cpp
        src/midi/midi_input_winmm.cpp
    )

    target_include_directories(realtime_synth PRIVATE
        src
        src/audio
        src/synth
        src/filters
    )

    target_compile_definitions(realtime_synth PRIVATE
        NOMINMAX
    )

    target_link_libraries(realtime_synth PRIVATE
        ole32
        uuid
        winmm
        Threads::Threads
    )

    if(BUILD_TESTING)
        add_test(
            NAME realtime_synth_help
            COMMAND realtime_synth --help
        )
    endif()

    if(MINGW)
        target_compile_definitions(
            realtime_synth PRIVATE INITGUID
        )
    endif()

    if(MSVC)
        target_compile_options(
            realtime_synth PRIVATE /utf-8
        )
    endif()

endif()