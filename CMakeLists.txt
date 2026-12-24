cmake_minimum_required(VERSION 3.28)

project(antisnipe-obs-helper VERSION 0.2.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(libobs REQUIRED)
find_package(obs-frontend-api REQUIRED)
find_package(Qt6 REQUIRED COMPONENTS Network Widgets)

add_library(antisnipe-obs-helper MODULE
  src/antisnipe-helper.cpp
  src/obs-output-controller.cpp
)

target_include_directories(antisnipe-obs-helper PRIVATE src)
target_link_libraries(antisnipe-obs-helper PRIVATE OBS::libobs OBS::obs-frontend-api Qt6::Network Qt6::Widgets)

set_target_properties(antisnipe-obs-helper PROPERTIES
  PREFIX ""
  OUTPUT_NAME "antisnipe-obs-helper"
)

if(MSVC)
  # Keep the builder's folder paths out of the DLL.
  target_link_options(antisnipe-obs-helper PRIVATE "/PDBALTPATH:%_PDB%")
endif()
