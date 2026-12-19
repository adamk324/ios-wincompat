add_library(wincompat_host STATIC
  src/Platform.cpp
  src/VirtualMemory.cpp
  src/Sync.cpp
  src/Metrics.cpp
)

add_library(wincompat::host ALIAS wincompat_host)

target_include_directories(wincompat_host PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
  $<INSTALL_INTERFACE:include>
)

target_compile_features(wincompat_host PUBLIC cxx_std_20)

find_package(Threads REQUIRED)
target_link_libraries(wincompat_host PUBLIC Threads::Threads)

if(WIN32)
  target_link_libraries(wincompat_host PUBLIC psapi)
endif()

wincompat_set_warnings(wincompat_host)

include(GNUInstallDirs)
install(TARGETS wincompat_host
  ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
)
install(DIRECTORY include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
