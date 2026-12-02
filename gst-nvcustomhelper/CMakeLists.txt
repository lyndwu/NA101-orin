cmake_minimum_required(VERSION 3.28)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
  include("${CMAKE_CURRENT_SOURCE_DIR}/../../deepstream/sdk/cmake/DeepStreamComponent.cmake")
  ds_component_entry_point(TARGET libgstnvcustomhelper INSTALL_SUBDIR "nvutils/gst-nvcustomhelper")
  return()
endif()

if(NOT WIN32)
  return()
endif()

add_library(libgstnvcustomhelper SHARED gst-nvcustomevent.c)
target_include_directories(libgstnvcustomhelper PUBLIC
  ${GST_INCLUDE_DIRS}
  ${GLIB_INCLUDE_DIRS})
target_link_directories(libgstnvcustomhelper PRIVATE
  ${GST_LIBRARY_DIRS}
  ${GLIB_LIBRARY_DIRS})
target_link_libraries(libgstnvcustomhelper PRIVATE
  ${GST_LIBRARIES}
  ${GLIB_LIBRARIES})
install(TARGETS libgstnvcustomhelper DESTINATION ${NVDS_CMAKE_INSTALL_PATH}/lib)
