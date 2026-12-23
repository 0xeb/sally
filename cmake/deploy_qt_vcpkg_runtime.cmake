# SPDX-FileCopyrightText: 2026 Elias Bachaalany
# SPDX-License-Identifier: GPL-2.0-or-later

if(NOT DEFINED VCPKG_INSTALLED_ROOT OR NOT DEFINED TARGET_TRIPLET OR
   NOT DEFINED CONFIGURATION OR NOT DEFINED DESTINATION)
  message(FATAL_ERROR "Qt vcpkg runtime deployment arguments are incomplete.")
endif()

if(CONFIGURATION STREQUAL "Debug")
  set(runtime_dir "${VCPKG_INSTALLED_ROOT}/${TARGET_TRIPLET}/debug/bin")
else()
  set(runtime_dir "${VCPKG_INSTALLED_ROOT}/${TARGET_TRIPLET}/bin")
endif()

file(GLOB runtime_dlls "${runtime_dir}/*.dll")
if(NOT runtime_dlls)
  message(FATAL_ERROR "No vcpkg runtime DLLs were found in ${runtime_dir}.")
endif()
file(COPY ${runtime_dlls} DESTINATION "${DESTINATION}")
