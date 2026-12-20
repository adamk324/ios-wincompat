enable_language(OBJCXX)

find_library(UIKIT_FRAMEWORK UIKit REQUIRED)
find_library(FOUNDATION_FRAMEWORK Foundation REQUIRED)
find_library(QUARTZCORE_FRAMEWORK QuartzCore REQUIRED)
find_library(METAL_FRAMEWORK Metal REQUIRED)

add_executable(WinCompatApp MACOSX_BUNDLE main.mm GuestTest.cpp)

set_target_properties(WinCompatApp PROPERTIES
  OUTPUT_NAME "WinCompatApp"
  MACOSX_BUNDLE_BUNDLE_NAME "WinCompat"
  MACOSX_BUNDLE_GUI_IDENTIFIER "com.adamk324.wincompat"
  MACOSX_BUNDLE_BUNDLE_VERSION "0.1.0"
  MACOSX_BUNDLE_SHORT_VERSION_STRING "0.1"
  MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/Info.plist"
  XCODE_ATTRIBUTE_CODE_SIGNING_ALLOWED "NO"
  XCODE_ATTRIBUTE_CODE_SIGNING_REQUIRED "NO"
  XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "com.adamk324.wincompat"
)

target_compile_options(WinCompatApp PRIVATE -fobjc-arc)

target_link_libraries(WinCompatApp PRIVATE
  wincompat_host
  ${UIKIT_FRAMEWORK}
  ${FOUNDATION_FRAMEWORK}
  ${QUARTZCORE_FRAMEWORK}
  ${METAL_FRAMEWORK}
)

if(WINCOMPAT_ENABLE_FEX)
  if(NOT WINCOMPAT_FEX_SOURCE_DIR OR NOT WINCOMPAT_FEX_BUILD_DIR)
    message(FATAL_ERROR
      "WINCOMPAT_ENABLE_FEX requires WINCOMPAT_FEX_SOURCE_DIR and "
      "WINCOMPAT_FEX_BUILD_DIR")
  endif()

  target_compile_definitions(WinCompatApp PRIVATE
    WINCOMPAT_HAVE_FEX=1
    ARCHITECTURE_arm64=1
    JIT_ARM64=1
  )

  target_include_directories(WinCompatApp PRIVATE
    ${WINCOMPAT_FEX_SOURCE_DIR}/FEXCore/include
    ${WINCOMPAT_FEX_SOURCE_DIR}/FEXHeaderUtils
    ${WINCOMPAT_FEX_SOURCE_DIR}/External/fmt/include
    ${WINCOMPAT_FEX_SOURCE_DIR}/External/unordered_dense/include
    ${WINCOMPAT_FEX_SOURCE_DIR}/External/range-v3/include
    ${WINCOMPAT_FEX_BUILD_DIR}/include
  )

  target_link_libraries(WinCompatApp PRIVATE
    ${WINCOMPAT_FEX_BUILD_DIR}/FEXCore/Source/libFEXCore.a
    ${WINCOMPAT_FEX_BUILD_DIR}/FEXCore/Source/libFEXCore_Base.a
    ${WINCOMPAT_FEX_BUILD_DIR}/FEXCore/Source/libJemallocLibs.a
    ${WINCOMPAT_FEX_BUILD_DIR}/External/fmt/libfmt.a
    ${WINCOMPAT_FEX_BUILD_DIR}/External/xxhash/cmake_unofficial/libxxhash.a
    ${WINCOMPAT_FEX_BUILD_DIR}/External/cephes/libcephes_128bit.a
    ${WINCOMPAT_FEX_BUILD_DIR}/External/SoftFloat-3e/libsoftfloat_3e.a
  )
endif()
