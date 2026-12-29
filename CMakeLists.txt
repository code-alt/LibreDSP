cmake_minimum_required(VERSION 3.22)
project(LibreDSP VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()

# Build the C++ runtime in, so the plugins load on Windows machines that never installed it.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# Uses a JUCE folder you already have, otherwise downloads the same version.
set(LIBREDSP_JUCE_DIR "" CACHE PATH "Path to a JUCE checkout")
if(NOT LIBREDSP_JUCE_DIR AND EXISTS "C:/JUCE/CMakeLists.txt")
  set(LIBREDSP_JUCE_DIR "C:/JUCE")
endif()
if(LIBREDSP_JUCE_DIR)
  add_subdirectory("${LIBREDSP_JUCE_DIR}" JUCE EXCLUDE_FROM_ALL)
else()
  include(FetchContent)
  FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 9.0.3 GIT_SHALLOW ON)
  FetchContent_MakeAvailable(JUCE)
endif()

add_library(ldsp_fft STATIC third_party/pffft/pffft.c)
target_include_directories(ldsp_fft PUBLIC third_party/pffft)
set_target_properties(ldsp_fft PROPERTIES POSITION_INDEPENDENT_CODE ON)

juce_add_binary_data(ldsp_fonts SOURCES
  assets/fonts/YoungSerif-Regular.ttf
  assets/fonts/IBMPlexSansCondensed-Medium.ttf)

set(LDSP_SHARED
  ${CMAKE_CURRENT_SOURCE_DIR}/shared/plugin.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/shared/editor.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/shared/player.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/shared/samples.cpp)
set(LDSP_PLUGIN_SOURCES "")
set(LDSP_SOUNDS "")
set(LDSP_FAST_MATH $<IF:$<CXX_COMPILER_ID:MSVC>,/fp:fast,-ffast-math>)

# Options after the description: INSTRUMENT, NOTES_IN, NOTES_OUT. They have to match the plugin's Info.
# SOUNDS lists packs from assets/sounds to build in; <name>_sounds.h then finds them.
function(ldsp_plugin name code categories description)
  cmake_parse_arguments(ARG "INSTRUMENT;NOTES_IN;NOTES_OUT" "" "SOUNDS" ${ARGN})
  foreach(option INSTRUMENT NOTES_IN NOTES_OUT)
    if(ARG_${option})
      set(ARG_${option} TRUE)
    else()
      set(ARG_${option} FALSE)
    endif()
  endforeach()
  set(kind Fx)
  if(ARG_INSTRUMENT)
    set(kind Instrument)
  endif()
  string(TOLOWER ${name} lower)
  set(source ${CMAKE_CURRENT_SOURCE_DIR}/plugins/${lower}/${lower}.cpp)
  set(formats VST3)
  if(APPLE)
    list(APPEND formats AU)
  endif()

  juce_add_plugin(${name}
    PRODUCT_NAME "${name}"
    DESCRIPTION "${description}"
    COMPANY_NAME "LibreDSP"
    BUNDLE_ID "org.libredsp.${lower}"
    PLUGIN_MANUFACTURER_CODE Ldsp
    PLUGIN_CODE ${code}
    FORMATS ${formats}
    IS_SYNTH ${ARG_INSTRUMENT}
    NEEDS_MIDI_INPUT ${ARG_NOTES_IN}
    NEEDS_MIDI_OUTPUT ${ARG_NOTES_OUT}
    VST3_CATEGORIES ${kind} ${categories}
    NEEDS_WEB_BROWSER FALSE
    NEEDS_CURL FALSE)
  target_sources(${name} PRIVATE ${source} ${LDSP_SHARED})
  target_include_directories(${name} PRIVATE shared)
  target_compile_definitions(${name} PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
  set_source_files_properties(${source} PROPERTIES COMPILE_OPTIONS "${LDSP_FAST_MATH}")
  target_link_libraries(${name}
    PRIVATE juce::juce_audio_utils ldsp_fft ldsp_fonts
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)
  set(LDSP_PLUGIN_SOURCES ${LDSP_PLUGIN_SOURCES} ${source} PARENT_SCOPE)
  if(ARG_SOUNDS)
    set(files "")
    foreach(pack ${ARG_SOUNDS})
      list(APPEND files assets/sounds/${pack}.ogg assets/sounds/${pack}.txt)
    endforeach()
    juce_add_binary_data(ldsp_${lower}_sounds HEADER_NAME ${lower}_sounds.h NAMESPACE ${lower}_sounds SOURCES ${files})
    target_link_libraries(${name} PRIVATE ldsp_${lower}_sounds)
    set(LDSP_SOUNDS ${LDSP_SOUNDS} ldsp_${lower}_sounds PARENT_SCOPE)
  endif()
endfunction()

# The four-letter codes identify a plugin inside saved projects. Rename freely, but never change a code after release.
ldsp_plugin(Lurch  Lrch Modulation "Step-pattern volume, filter, drive, bend, pan and reverb")
ldsp_plugin(Scald  Scld Distortion "Three-band distortion with tuned feedback")
ldsp_plugin(Throng Thrg Modulation "Flocking chorus, doubler and widener")
ldsp_plugin(Flurry Flry Delay      "Granular delay")
ldsp_plugin(Suede  Sued EQ         "Resonance smoother that can also ring")
ldsp_plugin(Zinc   Zinc Filter     "Phase dispersion with feedback")
ldsp_plugin(Lilt   Lilt Pitch\ Shift "Playable vocal harmonizer" NOTES_IN)
ldsp_plugin(Racket Rckt Drum       "Drummer that listens to the song" INSTRUMENT NOTES_IN NOTES_OUT
  SOUNDS studio bigroom jazz brushes dusty eight nine trap iron)
ldsp_plugin(Prowl  Prwl Synth      "Bass player that listens to the song" INSTRUMENT NOTES_IN NOTES_OUT
  SOUNDS finger pick mellow upright)
ldsp_plugin(Swoon  Swon Synth      "One-finger chords" INSTRUMENT NOTES_IN NOTES_OUT
  SOUNDS rhodes grand felt fm guitar vibes strings)

# Every plugin in one program: tests, speed measurements, renders and window screenshots.
juce_add_console_app(lab PRODUCT_NAME "lab")
target_sources(lab PRIVATE lab/lab.cpp ${LDSP_SHARED} ${LDSP_PLUGIN_SOURCES})
target_include_directories(lab PRIVATE shared)
target_compile_definitions(lab PRIVATE LDSP_LAB=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_PLUGINHOST_VST3=1)
target_link_libraries(lab
  PRIVATE juce::juce_audio_utils ldsp_fft ldsp_fonts ${LDSP_SOUNDS}
  PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)
