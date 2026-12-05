cmake_minimum_required(VERSION 3.16)
project(DmxV2 VERSION 2.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(DMXV2_BUILD_GUI   "Compila l'app grafica FLTK" ON)
option(DMXV2_BUILD_TESTS "Compila i test del core" ON)

if(MSVC)
  add_compile_options(/W3 /utf-8 /permissive-)
  add_compile_definitions(_CRT_SECURE_NO_WARNINGS NOMINMAX WIN32_LEAN_AND_MEAN)
else()
  add_compile_options(-Wall -Wextra)
endif()

find_package(Threads REQUIRED)

# ---------------------------------------------------------------- core
add_library(dmxcore STATIC
  src/core/json.cpp
  src/core/show.cpp
  src/core/dmx_output.cpp
  src/core/serial_port_win.cpp
  src/core/serial_port_posix.cpp
  src/core/serial_linux_baud.cpp
)
target_include_directories(dmxcore PUBLIC src/core)
target_link_libraries(dmxcore PUBLIC Threads::Threads)
if(WIN32)
  target_link_libraries(dmxcore PUBLIC setupapi winmm)
elseif(APPLE)
  target_link_libraries(dmxcore PUBLIC "-framework IOKit" "-framework CoreFoundation")
endif()

# ---------------------------------------------------------------- CLI
add_executable(dmxcli src/cli/dmxcli.cpp)
target_link_libraries(dmxcli PRIVATE dmxcore)

# ---------------------------------------------------------------- test
if(DMXV2_BUILD_TESTS)
  add_executable(dmxcore_test tests/core_test.cpp)
  target_link_libraries(dmxcore_test PRIVATE dmxcore)
  enable_testing()
  add_test(NAME core COMMAND dmxcore_test)
endif()

# ---------------------------------------------------------------- GUI
if(DMXV2_BUILD_GUI)
  # FLTK 1.4: indica la cartella di build/installazione con -DFLTK_DIR=...
  # (deve contenere FLTKConfig.cmake), es. il fork in C:/AB_Project/ABLib/fltk-1.4.2_VS2022_X64/build
  find_package(FLTK 1.4 CONFIG QUIET)
  if(FLTK_FOUND AND TARGET fltk::fltk)
    set(DMX_FLTK_LIBS fltk::fltk)
  else()
    find_package(FLTK REQUIRED)  # modulo classico di CMake
    set(DMX_FLTK_LIBS ${FLTK_LIBRARIES})
    include_directories(${FLTK_INCLUDE_DIR})
  endif()

  set(GUI_SRC src/gui/main.cpp src/gui/main_window.cpp src/gui/widgets.cpp)
  if(WIN32)
    add_executable(DmxV2 WIN32 ${GUI_SRC})
    if(MSVC)
      target_link_options(DmxV2 PRIVATE /ENTRY:mainCRTStartup)
    else()
      target_link_options(DmxV2 PRIVATE -mwindows)
    endif()
  elseif(APPLE)
    add_executable(DmxV2 MACOSX_BUNDLE ${GUI_SRC})
    set_target_properties(DmxV2 PROPERTIES
      MACOSX_BUNDLE_BUNDLE_NAME "DMX V2"
      MACOSX_BUNDLE_GUI_IDENTIFIER "it.progettivari.dmxv2"
      MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION})
  else()
    add_executable(DmxV2 ${GUI_SRC})
  endif()
  target_link_libraries(DmxV2 PRIVATE dmxcore ${DMX_FLTK_LIBS})

  # profili personalizzati accanto all'eseguibile
  add_custom_command(TARGET DmxV2 POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${CMAKE_SOURCE_DIR}/profiles.json $<TARGET_FILE_DIR:DmxV2>/profiles.json)
endif()

# ---------------------------------------------------------------- installazione (Linux)
# cmake --install out/build/linux-release --prefix ~/.local   (oppure /usr/local con sudo)
if(UNIX AND NOT APPLE)
  include(GNUInstallDirs)
  install(TARGETS dmxcli RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
  if(TARGET DmxV2)
    install(TARGETS DmxV2 RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
  endif()
  install(FILES profiles.json DESTINATION ${CMAKE_INSTALL_DATADIR}/dmxv2)
  install(FILES packaging/linux/dmxv2.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
  install(FILES packaging/linux/dmxv2.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
  install(FILES packaging/linux/dmxv2-128.png DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/128x128/apps RENAME dmxv2.png)
endif()

# ---------------------------------------------------------------- Linux da Visual Studio (WSL)
# Aggiunge alla soluzione di Windows il progetto "DmxV2_Linux": compilandolo, la versione Linux
# viene compilata dentro WSL (Ubuntu) con i preset linux-debug / linux-release di CMakePresets.json.
# Requisiti: WSL con Ubuntu e scripts/setup-wsl.sh eseguito una volta.
option(DMXV2_LINUX_VIA_WSL "Progetto DmxV2_Linux che compila la versione Linux in WSL" ON)
if(DMXV2_LINUX_VIA_WSL AND (WIN32 OR DMXV2_TEST_WSL_TARGET))
  if(DMXV2_TEST_WSL_TARGET)
    set(WSL_EXE ${DMXV2_TEST_WSL_TARGET})  # solo per prove fuori da Windows
  else()
    find_program(WSL_EXE wsl.exe)
  endif()
  if(WSL_EXE)
    # C:/Progetti/... -> /mnt/c/Progetti/...
    set(_src "${CMAKE_SOURCE_DIR}")
    if(_src MATCHES "^([A-Za-z]):/(.*)$")
      string(TOLOWER "${CMAKE_MATCH_1}" _drive)
      set(DMXV2_WSL_SRC "/mnt/${_drive}/${CMAKE_MATCH_2}")
    else()
      set(DMXV2_WSL_SRC "${_src}")
    endif()
    set(_cfg "$<IF:$<CONFIG:Debug>,debug,release>")
    add_custom_target(DmxV2_Linux
      COMMAND ${WSL_EXE} -e bash "${DMXV2_WSL_SRC}/scripts/build-linux.sh" ${_cfg}
      COMMENT "Compilazione della versione Linux in WSL (linux-${_cfg})"
      VERBATIM USES_TERMINAL)
    # Con DmxV2_Linux come progetto di avvio, F5 apre la versione Linux (WSLg)
    set_target_properties(DmxV2_Linux PROPERTIES
      VS_DEBUGGER_COMMAND "${WSL_EXE}"
      VS_DEBUGGER_COMMAND_ARGUMENTS "-e bash ${DMXV2_WSL_SRC}/scripts/run-linux.sh ${_cfg}")
  else()
    message(STATUS "wsl.exe non trovato: progetto DmxV2_Linux non creato")
  endif()
endif()
