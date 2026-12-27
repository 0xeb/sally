# SPDX-FileCopyrightText: 2026 Elias Bachaalany
# SPDX-License-Identifier: GPL-2.0-or-later

add_executable(fcremote
  "${SAL_PLUGINS}/filecomp/fcremote/messages_fcremote.cpp"
  "${SAL_PLUGINS}/filecomp/fcremote/rtc_stubs_fcremote.cpp"
  "${SAL_PLUGINS}/filecomp/fcremote/fcremote.cpp"
  "${SAL_PLUGINS}/filecomp/fcremote/fcremote.rc"
)
sal_set_rc_platform_defines("${SAL_PLUGINS}/filecomp/fcremote/fcremote.rc")

target_include_directories(fcremote PRIVATE
  "${SAL_PLUGINS}/filecomp/fcremote"
  "${SAL_PLUGINS}/filecomp"
  "${SAL_SHARED}/plugcore"
  ${SAL_COMMON_INCLUDES}
)

target_compile_definitions(fcremote PRIVATE
  WIN32 _WINDOWS
  WINVER=0x0601 _WIN32_WINNT=0x0601 _WIN32_IE=0x0800
  _CRT_SECURE_NO_WARNINGS _SCL_SECURE_NO_WARNINGS
)

if(MSVC)
  set_property(TARGET fcremote PROPERTY MSVC_RUNTIME_LIBRARY MultiThreaded)
  target_compile_options(fcremote PRIVATE /MP /W3 /GS- /Oi-)
  set_source_files_properties(
    "${SAL_PLUGINS}/filecomp/fcremote/messages_fcremote.cpp"
    "${SAL_PLUGINS}/filecomp/fcremote/rtc_stubs_fcremote.cpp"
    "${SAL_PLUGINS}/filecomp/fcremote/fcremote.cpp"
    PROPERTIES VS_SETTINGS "ExceptionHandling=false"
  )
  # VS_SETTINGS only reaches Visual Studio projects; other generators (Ninja,
  # the clang-cl cross-build) need the flag itself: fcremote has no CRT.
  if(NOT CMAKE_GENERATOR MATCHES "Visual Studio")
    # Remove CMake's default for this helper only. Passing both switches triggers D9025.
    string(REGEX REPLACE "(^| )[/-]EHsc( |$)" "\\1\\2" CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS}")
    target_compile_options(fcremote PRIVATE /EHs-c-)
  endif()
  target_link_options(fcremote PRIVATE
    /SUBSYSTEM:WINDOWS
    /MANIFEST:NO
    /NODEFAULTLIB
    /ENTRY:WinMainCRTStartup
  )
  target_link_libraries(fcremote PRIVATE kernel32 user32)
endif()

set_target_properties(fcremote PROPERTIES
  OUTPUT_NAME "fcremote"
  RUNTIME_OUTPUT_DIRECTORY "${SAL_OUTPUT_BASE}/$<CONFIG>_${SAL_PLATFORM}/plugins/filecomp"
)

if(WIN32)
  install(TARGETS fcremote RUNTIME DESTINATION "plugins/filecomp")
  set_property(GLOBAL APPEND PROPERTY SAL_EXTRA_POPULATE_DEPS fcremote)
endif()
