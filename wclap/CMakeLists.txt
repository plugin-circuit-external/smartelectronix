# The Smartelectronix plugins as WCLAPs, see circuit-forge/cmake/circuit-forge.cmake for the two configurations. One configuration
# builds one of the 11 (CIRCUIT_FORGE_BUNDLE). Title and description are in port.toml. No submodules are needed.
cmake_minimum_required(VERSION 3.25)
project(smartelectronix-wclap LANGUAGES C CXX ASM)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CIRCUIT_FORGE "${CMAKE_CURRENT_LIST_DIR}/../../circuit-forge" CACHE PATH "circuit-forge checkout")
set(CIRCUIT_FORGE_BUNDLE "smexoscope" CACHE STRING "one of the names below")

# bundle, also the folder of the original | width | height of the editor, 0 for the kit's page in place of JUCE's generic one | CLAP features
set(PLUGINS
    "anechoicroomsimulator|302|192|utility"
    "bitmurderer|428|220|bitcrusher,distortion"
    "bouncy|0|0|delay"
    "crazyivan|0|0|distortion,delay"
    "cyanide2|380|350|distortion"
    "h2o|287|166|compressor"
    "madshifta|432|360|pitch-shifter,delay"
    "onepingonly|0|0|instrument,synthesizer"
    "smexoscope|825|300|analyzer,utility"
    "supaphaser|600|212|phaser"
    "supatrigga|640|400|glitch"
)

set(FEATURES "")
foreach(plugin IN LISTS PLUGINS)
    if(plugin MATCHES "^${CIRCUIT_FORGE_BUNDLE}\\|(.*)\\|(.*)\\|(.*)$")
        set(WIDTH "${CMAKE_MATCH_1}")
        set(HEIGHT "${CMAKE_MATCH_2}")
        set(FEATURES "${CMAKE_MATCH_3}")
    endif()
endforeach()
if(NOT FEATURES)
    message(FATAL_ERROR "wclap/CMakeLists.txt has no ${CIRCUIT_FORGE_BUNDLE}")
endif()

if(EMSCRIPTEN AND WIDTH EQUAL 0)
    return()
endif()

set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS port.toml)
file(READ port.toml TEXTS)
if(NOT TEXTS MATCHES "\\[bundle\\.${CIRCUIT_FORGE_BUNDLE}\\]\ntitle = \"([^\"]+)\"\ndescription = \"([^\"]+)\"")
    message(FATAL_ERROR "wclap/port.toml has no title and description of ${CIRCUIT_FORGE_BUNDLE}")
endif()
set(NAME "${CMAKE_MATCH_1}")
set(DESCRIPTION "${CMAKE_MATCH_2}")

set(IS_SYNTH 0)
if(FEATURES MATCHES "instrument")
    set(IS_SYNTH 1)
else()
    string(PREPEND FEATURES "audio-effect,")
endif()

# What the original says itself: MIDI, sources, pictures and fonts
set(SOURCE "${CMAKE_CURRENT_LIST_DIR}/../${CIRCUIT_FORGE_BUNDLE}")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${SOURCE}/CMakeLists.txt")
file(READ "${SOURCE}/CMakeLists.txt" ORIGINAL)
set(WANTS_MIDI 0)
if(ORIGINAL MATCHES "NEEDS_MIDI_INPUT TRUE")
    set(WANTS_MIDI 1)
endif()
string(REGEX MATCHALL "Source/[^\n]+\\.cpp" SOURCES "${ORIGINAL}")
string(REGEX MATCHALL "Resources/[^\n]+" RESOURCES "${ORIGINAL}")
list(TRANSFORM SOURCES PREPEND "${SOURCE}/")
list(TRANSFORM RESOURCES PREPEND "${SOURCE}/")

set(CIRCUIT_FORGE_JUCE_DEFINITIONS
    JucePlugin_Name="${NAME}" JucePlugin_Desc="${NAME}" JucePlugin_Manufacturer="Smartelectronix"
    JucePlugin_VersionString="1.0.0" JucePlugin_IsSynth=${IS_SYNTH} JucePlugin_WantsMidiInput=${WANTS_MIDI}
    JucePlugin_ProducesMidiOutput=0 JucePlugin_IsMidiEffect=0 JucePlugin_EditorRequiresKeyboardFocus=0)
include("${CIRCUIT_FORGE}/cmake/circuit-forge-juce.cmake")

set(BUNDLE "${CMAKE_BINARY_DIR}/${CIRCUIT_FORGE_BUNDLE}.wclap")
string(TOUPPER "SMARTELECTRONIX_${CIRCUIT_FORGE_BUNDLE}" WHICH)

add_library(plugin_processor OBJECT)
target_include_directories(plugin_processor PUBLIC "${SOURCE}/Source" "${CMAKE_CURRENT_BINARY_DIR}/generated")
target_compile_definitions(plugin_processor PUBLIC ${WHICH}=1)
target_compile_options(plugin_processor PRIVATE -w)
target_link_libraries(plugin_processor PUBLIC circuit_forge_juce)

if(CIRCUIT_FORGE_VARIANT STREQUAL "editor")
    if(RESOURCES)
        circuit_forge_binary_data(PICTURES BinaryData ${RESOURCES})
    endif()
    target_sources(plugin_processor PRIVATE ${SOURCES} ${PICTURES})
    circuit_forge_binary_data(WEB_FONTS WebFonts "${CMAKE_CURRENT_LIST_DIR}/fonts/LiberationSans-Regular.ttf"
        "${CMAKE_CURRENT_LIST_DIR}/fonts/LiberationSans-Bold.ttf")
    set(PAGE "${CMAKE_CURRENT_BINARY_DIR}/page/index.html")
    configure_file("${CMAKE_CURRENT_LIST_DIR}/index.html.in" "${PAGE}" @ONLY)

    add_executable(plugin_editor editor.cpp ${WEB_FONTS})
    target_link_libraries(plugin_editor PRIVATE plugin_processor)
    circuit_forge_editor(plugin_editor BUNDLE "${BUNDLE}" PAGE "${PAGE}")
else()
    list(FILTER SOURCES EXCLUDE REGEX "Source/UI/|Editor\\.cpp$")
    target_sources(plugin_processor PRIVATE ${SOURCES})
    target_compile_definitions(plugin_processor PRIVATE SMARTELECTRONIX_HEADLESS=1)

    string(REPLACE "," "\",\"" FEATURE_STRINGS "${FEATURES}")
    # module.cpp puts its guard around the original's processor
    file(READ "${SOURCE}/Source/PluginProcessor.cpp" ORIGINAL_PROCESSOR)
    if(NOT ORIGINAL_PROCESSOR MATCHES "createPluginFilter\\(\\)[ \r\n]*{[ \r\n]*return new ([A-Za-z0-9]+)")
        message(FATAL_ERROR "${CIRCUIT_FORGE_BUNDLE} has no createPluginFilter")
    endif()
    set(PROCESSOR "${CMAKE_MATCH_1}")
    add_executable(plugin_module module.cpp "${CIRCUIT_FORGE}/modules/wclap_juce/plugin.cpp")
    target_link_libraries(plugin_module PRIVATE plugin_processor)
    set_source_files_properties(module.cpp PROPERTIES COMPILE_DEFINITIONS
        "SMARTELECTRONIX_PROCESSOR=${PROCESSOR};SMARTELECTRONIX_WIDTH=${WIDTH};SMARTELECTRONIX_HEIGHT=${HEIGHT};SMARTELECTRONIX_FOLDER=\"${CIRCUIT_FORGE_BUNDLE}\";SMARTELECTRONIX_DESCRIPTION=\"${DESCRIPTION}\";SMARTELECTRONIX_FEATURES=\"${FEATURE_STRINGS}\"")
    if(CIRCUIT_FORGE_BUNDLE MATCHES "^(cyanide2|supaphaser)$") # the two with factory programs
        target_compile_definitions(plugin_module PRIVATE JUCE_WEBCLAP_PROGRAMS=1)
    endif()
    set_source_files_properties("${CIRCUIT_FORGE}/modules/wclap_juce/plugin.cpp" PROPERTIES COMPILE_DEFINITIONS createPluginFilter=createGuardedPlugin)
    if(WIDTH EQUAL 0)
        circuit_forge_page(plugin_module BUNDLE "${BUNDLE}")
    endif()
    circuit_forge_module(plugin_module BUNDLE "${BUNDLE}")
    add_custom_command(TARGET plugin_module POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy "${CMAKE_CURRENT_LIST_DIR}/../LICENSE" "${BUNDLE}/LICENSE" VERBATIM)
endif()
