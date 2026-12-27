# NuGet package restoration for Sally CMake build
# Restores packages listed in packages.config and sets variables for consuming them.

include_guard(GLOBAL)

set(SAL_PACKAGES_DIR "${CMAKE_BINARY_DIR}/packages")

# Non-Windows hosts (the clang-cl cross-build) cannot run nuget.exe. A .nupkg
# is a zip, so fetch the exact versions from packages.config and extract them
# into the same <id>.<version> layout that `nuget restore` produces.
set(NUGET_CONFIG "${SAL_ROOT}/src/packages.config")
if(NOT EXISTS "${NUGET_CONFIG}")
  # required: without it the WebView2 SDK would be missing silently
  message(FATAL_ERROR "NuGet package list not found: ${NUGET_CONFIG}")
endif()
if(NOT CMAKE_HOST_WIN32)
  if(EXISTS "${NUGET_CONFIG}")
    file(READ "${NUGET_CONFIG}" _sal_nuget_config)
    string(REGEX MATCHALL "<package id=\"[^\"]+\" version=\"[^\"]+\"" _sal_nuget_packages "${_sal_nuget_config}")
    foreach(_sal_nuget_package IN LISTS _sal_nuget_packages)
      string(REGEX REPLACE "<package id=\"([^\"]+)\" version=\"([^\"]+)\"" "\\1;\\2" _sal_nuget_pair "${_sal_nuget_package}")
      list(GET _sal_nuget_pair 0 _sal_nuget_id)
      list(GET _sal_nuget_pair 1 _sal_nuget_version)
      set(_sal_nuget_dir "${SAL_PACKAGES_DIR}/${_sal_nuget_id}.${_sal_nuget_version}")
      if(NOT EXISTS "${_sal_nuget_dir}")
        string(TOLOWER "${_sal_nuget_id}" _sal_nuget_lower)
        set(_sal_nuget_file "${CMAKE_BINARY_DIR}/${_sal_nuget_id}.${_sal_nuget_version}.nupkg")
        message(STATUS "Downloading ${_sal_nuget_id} ${_sal_nuget_version} (nupkg)...")
        file(DOWNLOAD
          "https://api.nuget.org/v3-flatcontainer/${_sal_nuget_lower}/${_sal_nuget_version}/${_sal_nuget_lower}.${_sal_nuget_version}.nupkg"
          "${_sal_nuget_file}" STATUS _sal_nuget_status)
        list(GET _sal_nuget_status 0 _sal_nuget_code)
        if(_sal_nuget_code EQUAL 0)
          file(ARCHIVE_EXTRACT INPUT "${_sal_nuget_file}" DESTINATION "${_sal_nuget_dir}")
        else()
          message(WARNING "Failed to download ${_sal_nuget_id}: ${_sal_nuget_status}")
        endif()
      endif()
    endforeach()
  endif()
else()
# Find nuget.exe on PATH or download it
find_program(NUGET_EXE nuget)
if(NOT NUGET_EXE)
  set(NUGET_EXE "${CMAKE_BINARY_DIR}/nuget.exe")
  if(NOT EXISTS "${NUGET_EXE}")
    message(STATUS "Downloading nuget.exe...")
    file(DOWNLOAD
      "https://dist.nuget.org/win-x86-commandline/latest/nuget.exe"
      "${NUGET_EXE}"
      STATUS NUGET_DL_STATUS
    )
    list(GET NUGET_DL_STATUS 0 NUGET_DL_CODE)
    if(NOT NUGET_DL_CODE EQUAL 0)
      message(FATAL_ERROR "Failed to download nuget.exe: ${NUGET_DL_STATUS}")
    endif()
  endif()
endif()

# Restore packages
if(EXISTS "${NUGET_CONFIG}")
  message(STATUS "Restoring NuGet packages...")
  execute_process(
    COMMAND "${NUGET_EXE}" restore "${NUGET_CONFIG}"
      -PackagesDirectory "${SAL_PACKAGES_DIR}"
      -NonInteractive
    RESULT_VARIABLE NUGET_RESULT
    OUTPUT_VARIABLE NUGET_OUTPUT
    ERROR_VARIABLE NUGET_ERROR
  )
  if(NOT NUGET_RESULT EQUAL 0)
    message(WARNING "NuGet restore failed (${NUGET_RESULT}): ${NUGET_ERROR}")
  endif()
endif()
endif() # CMAKE_HOST_WIN32

# Find WebView2 SDK package
file(GLOB WEBVIEW2_DIRS "${SAL_PACKAGES_DIR}/Microsoft.Web.WebView2.*")
if(WEBVIEW2_DIRS)
  list(GET WEBVIEW2_DIRS -1 WEBVIEW2_DIR)  # Use latest version if multiple
  set(WEBVIEW2_INCLUDE "${WEBVIEW2_DIR}/build/native/include")
  # Use static loader library (no WebView2Loader.dll to ship)
  set(WEBVIEW2_LIB_DIR "${WEBVIEW2_DIR}/build/native/${SAL_PLATFORM}")
  set(WEBVIEW2_LIB "${WEBVIEW2_LIB_DIR}/WebView2LoaderStatic.lib")
  if(EXISTS "${WEBVIEW2_INCLUDE}/WebView2.h" AND EXISTS "${WEBVIEW2_LIB}")
    message(STATUS "WebView2 SDK found: ${WEBVIEW2_DIR}")
    message(STATUS "  Include: ${WEBVIEW2_INCLUDE}")
    message(STATUS "  Lib: ${WEBVIEW2_LIB}")
  else()
    message(WARNING "WebView2 SDK package found but files missing")
    message(STATUS "  Expected include: ${WEBVIEW2_INCLUDE}/WebView2.h")
    message(STATUS "  Expected lib: ${WEBVIEW2_LIB}")
  endif()
else()
  message(WARNING "WebView2 SDK package not found in ${SAL_PACKAGES_DIR}")
endif()
