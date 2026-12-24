# =============================================================================
# PintaCast — DonatellaTech
# Envía vídeo, música, imágenes y enlaces a cualquier TV DLNA, con funciones
# ampliadas (pistas de audio y subtítulos) cuando el receptor es PintaTV.
#
# La versión se define SOLO aquí.
# =============================================================================
cmake_minimum_required(VERSION 3.16)

project(PintaCast VERSION 1.0.0 LANGUAGES CXX)

set(APP_NAME "PintaCast")
set(APP_ID   "pintacast")
set(APP_ORGANIZATION "DonatellaTech")
set(APP_ORGANIZATION_URL "https://donatellatech.com/")
set(APP_COPYRIGHT_YEAR "2026")
set(APP_WEBSITE "https://donatellatech.com/Pinta/")
set(APP_REPOSITORY "https://github.com/carlosperezco/PintaCast")

option(VTV_BUILD_GUI "Compilar la interfaz gráfica (GTK 3)" ON)

# Núcleo compartido: está en el repositorio de PintaTV, incluido como submódulo de git en
# external/PintaTV (git submodule update --init). Si no está, se usa la carpeta hermana
# ../PC/core (espacio de trabajo con los dos proyectos uno junto al otro).
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/external/PintaTV/core/CMakeLists.txt")
    set(_vtv_core_default "${CMAKE_CURRENT_SOURCE_DIR}/external/PintaTV/core")
else()
    set(_vtv_core_default "${CMAKE_CURRENT_SOURCE_DIR}/../PC/core")
endif()
set(VTV_CORE_DIR "${_vtv_core_default}" CACHE PATH "Carpeta del núcleo vtvcore")
if(NOT EXISTS "${VTV_CORE_DIR}/CMakeLists.txt")
    message(FATAL_ERROR "No se encuentra el núcleo en '${VTV_CORE_DIR}'.\n"
                        "Ejecute: git submodule update --init   (o indique -DVTV_CORE_DIR=...)")
endif()
message(STATUS "Núcleo: ${VTV_CORE_DIR}")

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Tipo de compilación" FORCE)
endif()
if(MSVC)
    add_compile_options(/W4 /utf-8)
else()
    add_compile_options(-Wall -Wextra)
endif()

add_subdirectory(${VTV_CORE_DIR} ${CMAKE_CURRENT_BINARY_DIR}/vtvcore)

configure_file(app/version.h.in ${CMAKE_CURRENT_BINARY_DIR}/generated/version.h @ONLY)

set(APP_SOURCES app/main.cpp app/app_settings.cpp app/cli.cpp)
if(WIN32)
    enable_language(RC)
    set(ICON_FILE ${CMAKE_CURRENT_SOURCE_DIR}/assets/icon.ico)
    configure_file(app/app.rc.in ${CMAKE_CURRENT_BINARY_DIR}/generated/${APP_ID}.rc @ONLY)
    list(APPEND APP_SOURCES ${CMAKE_CURRENT_BINARY_DIR}/generated/${APP_ID}.rc)
endif()

if(VTV_BUILD_GUI)
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(GTK3 REQUIRED IMPORTED_TARGET gtk+-3.0)
    # MSYS2: algunos .pc declaran rutas como "/ucrt64/include" que CMake no encuentra.
    get_target_property(_dirs PkgConfig::GTK3 INTERFACE_INCLUDE_DIRECTORIES)
    if(_dirs)
        set(_valid "")
        foreach(_d IN LISTS _dirs)
            if(EXISTS "${_d}")
                list(APPEND _valid "${_d}")
            endif()
        endforeach()
        set_target_properties(PkgConfig::GTK3 PROPERTIES INTERFACE_INCLUDE_DIRECTORIES "${_valid}")
    endif()
    list(APPEND APP_SOURCES gui/sender_window.cpp)
    add_executable(${APP_ID} WIN32 ${APP_SOURCES})
    target_link_libraries(${APP_ID} PRIVATE PkgConfig::GTK3)
else()
    add_executable(${APP_ID} ${APP_SOURCES})
    target_compile_definitions(${APP_ID} PRIVATE VTV_NO_GUI=1)
endif()

target_include_directories(${APP_ID} PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/generated ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(${APP_ID} PRIVATE vtvsender vtvcore)
if(WIN32)
    target_link_libraries(${APP_ID} PRIVATE shell32)   # CommandLineToArgvW
endif()

add_custom_command(TARGET ${APP_ID} POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_CURRENT_SOURCE_DIR}/config $<TARGET_FILE_DIR:${APP_ID}>/config
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_CURRENT_SOURCE_DIR}/lang   $<TARGET_FILE_DIR:${APP_ID}>/lang
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_CURRENT_SOURCE_DIR}/assets $<TARGET_FILE_DIR:${APP_ID}>/assets
    COMMENT "Copiando recursos junto al ejecutable"
)

install(TARGETS ${APP_ID} RUNTIME DESTINATION bin)
install(DIRECTORY config lang assets DESTINATION share/${APP_ID})

# Escritorio Linux: entrada del menú de aplicaciones, iconos del tema y ficha AppStream.
if(UNIX AND NOT APPLE)
    install(FILES packaging/linux/pintacast.desktop DESTINATION share/applications)
    install(FILES packaging/linux/com.donatellatech.PintaCast.metainfo.xml DESTINATION share/metainfo)
    foreach(size 16 24 32 48 64 128 256 512)
        install(FILES assets/icon-${size}.png
                DESTINATION share/icons/hicolor/${size}x${size}/apps RENAME pintacast.png)
    endforeach()
    install(FILES assets/icon.svg DESTINATION share/icons/hicolor/scalable/apps RENAME pintacast.svg)
endif()
