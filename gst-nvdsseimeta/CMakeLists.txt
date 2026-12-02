##################################################################################################
# SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
# SPDX-License-Identifier: LicenseRef-NvidiaProprietary
#
# NVIDIA CORPORATION and its licensors retain all intellectual property
# and proprietary rights in and to this software, related documentation
# and any modifications thereto. Any use, reproduction, disclosure or
# distribution of this software and related documentation without an express
# license agreement from NVIDIA CORPORATION is strictly prohibited.
#
#################################################################################################

cmake_minimum_required(VERSION 3.28)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
  include("${CMAKE_CURRENT_SOURCE_DIR}/../../deepstream/sdk/cmake/DeepStreamComponent.cmake")
  ds_component_entry_point(TARGET libgstnvdsseimeta INSTALL_SUBDIR "nvutils/gst-nvdsseimeta")
  return()
endif()

project(libgstnvdsseimeta)

set(SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/gstnvdsseimeta.cpp)
source_group( "sources" FILES ${SOURCES})

add_library(libgstnvdsseimeta SHARED ${SOURCES})

target_compile_features(libgstnvdsseimeta PRIVATE cxx_std_11)
set_target_properties(libgstnvdsseimeta PROPERTIES POSITION_INDEPENDENT_CODE ON)

target_include_directories(libgstnvdsseimeta PUBLIC 
    ${CUDAToolkit_INCLUDE_DIRS} 
    ${GST_INCLUDE_DIRS} 
    ${GLIB_INCLUDE_DIRS})

target_link_directories(libgstnvdsseimeta PUBLIC 
    ${GLIB_LIBRARY_DIRS}
    ${GST_LIBRARY_DIRS})

target_link_libraries(libgstnvdsseimeta PUBLIC 
    CUDA::cudart
    CUDA::cuda_driver
    ${GST_LIBRARIES})

install(TARGETS libgstnvdsseimeta DESTINATION ${NVDS_CMAKE_INSTALL_PATH}/lib)

  
