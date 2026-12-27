# SPDX-FileCopyrightText: 2026 Elias Bachaalany
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Self-contained relocatable Linux bundle for sally-qt (target sally_qt_bundle,
# cmake/sal_qt_frontend_posix.cmake). Run as a script (cmake -P) with:
#   SAL_PROGRAM_DIR  the built program's folder (sally-qt, lang/, utils/, convert/, plugins/, doc/)
#   SAL_BUNDLE       the bundle directory to create (replaced whole)
#   SAL_QT_PLUGINS   the Qt build's plugins directory
#   SAL_QT_LIBS      the Qt build's library directory
#   SAL_VERSION      version string from spl_vers.h
#   SAL_CHANNEL      optional Qt channel suffix (e.g. alpha, beta)

foreach(var SAL_PROGRAM_DIR SAL_BUNDLE SAL_QT_PLUGINS SAL_QT_LIBS SAL_VERSION)
  if(NOT DEFINED ${var})
    message(FATAL_ERROR "sal_linux_bundle.cmake: ${var} is not set")
  endif()
endforeach()

file(REMOVE_RECURSE "${SAL_BUNDLE}")
file(MAKE_DIRECTORY "${SAL_BUNDLE}/bin" "${SAL_BUNDLE}/lib" "${SAL_BUNDLE}/Qt6/plugins")

file(COPY "${SAL_PROGRAM_DIR}/sally-qt" DESTINATION "${SAL_BUNDLE}/bin")
foreach(_dir lang utils convert plugins doc)
  if(EXISTS "${SAL_PROGRAM_DIR}/${_dir}")
    file(COPY "${SAL_PROGRAM_DIR}/${_dir}" DESTINATION "${SAL_BUNDLE}/bin")
  endif()
endforeach()

# Fail before dependency collection if the default plugin payload is incomplete.
set(SAL_PACKAGE_PLUGINS "${SAL_BUNDLE}/bin/plugins")
set(SAL_PACKAGE_PLATFORM linux)
include("${CMAKE_CURRENT_LIST_DIR}/scripts/check-package-plugins.cmake")

foreach(_kind platforms styles imageformats iconengines platformthemes printsupport xcbglintegrations
              wayland-decoration-client wayland-graphics-integration-client wayland-shell-integration)
  file(GLOB _found "${SAL_QT_PLUGINS}/${_kind}/*.so")
  list(FILTER _found EXCLUDE REGEX "/libq(minimal|offscreen|linuxfb|vnc)\\.so$")
  if(_found)
    file(MAKE_DIRECTORY "${SAL_BUNDLE}/Qt6/plugins/${_kind}")
    file(COPY ${_found} DESTINATION "${SAL_BUNDLE}/Qt6/plugins/${_kind}")
  endif()
endforeach()

# Collect every non-glibc, non-GPU shared library transitively required by the binary,
# bundled Sally plugins, and Qt plugins. The C++ runtime goes into lib/compat so the
# launcher only loads it when the host's libstdc++ is missing or older.
set(_collect_script "
set -euo pipefail
bundle=\"$1\"
qt_libs=\"$2\"

GLIBC_RE='^(linux-vdso\\.so|ld-linux|libc\\.so|libm\\.so|libdl\\.so|libpthread\\.so|librt\\.so|libresolv\\.so|libutil\\.so|libanl\\.so|libnsl\\.so|libmvec\\.so)'
HOST_RE='^(libGL|libEGL|libGLX|libGLdispatch|libOpenGL|libvulkan|libdrm|libgbm|libnvidia|libwayland)'
COMPAT_RE='^(libstdc\\+\\+\\.so|libgcc_s\\.so|libgomp\\.so|libatomic\\.so)'

elfs() {
  find \"$bundle/bin\" \"$bundle/lib\" \"$bundle/Qt6\" -type f 2>/dev/null | while IFS= read -r f; do
    [ \"$(head -c 4 \"$f\" | od -An -c | tr -d ' \\n')\" = '177ELF' ] && printf '%s\\n' \"$f\"
  done
}

changed=1
missing=''
while [ \"$changed\" = 1 ]; do
  changed=0
  while IFS= read -r f; do
    while read -r name _ path _; do
      if [ \"$path\" = 'not' ]; then
        missing=\"$missing$f needs $name (not found)\"$'\\n'
        continue
      fi
      case \"$name\" in /*) continue ;; esac
      case \"$path\" in /*) ;; *) continue ;; esac
      case \"$path\" in \"$bundle\"/*) continue ;; esac
      [[ \"$name\" =~ $GLIBC_RE || \"$name\" =~ $HOST_RE ]] && continue
      dest=\"$bundle/lib\"
      [[ \"$name\" =~ $COMPAT_RE ]] && dest=\"$bundle/lib/compat\"
      [ -e \"$dest/$name\" ] && continue
      mkdir -p \"$dest\"
      cp -L \"$path\" \"$dest/$name\"
      chmod u+w \"$dest/$name\"
      changed=1
    done < <(env LD_LIBRARY_PATH=\"$bundle/lib:$bundle/lib/compat:$qt_libs\${LD_LIBRARY_PATH:+:\$LD_LIBRARY_PATH}\" ldd \"$f\" 2>/dev/null | grep ' => ' || true)
  done < <(elfs)
done

if [ -n \"$missing\" ]; then
  printf 'sal_linux_bundle.cmake: unresolved shared libraries:\\n%s' \"$missing\" >&2
  exit 1
fi
")

execute_process(
  COMMAND bash -c "${_collect_script}" -- "${SAL_BUNDLE}" "${SAL_QT_LIBS}"
  RESULT_VARIABLE _rc
)
if(NOT _rc EQUAL 0)
  message(FATAL_ERROR "sal_linux_bundle.cmake: failed to bundle shared libraries (${_rc})")
endif()

set(_display_version "Sally ${SAL_VERSION}")
if(DEFINED SAL_CHANNEL AND NOT SAL_CHANNEL STREQUAL "")
  if(SAL_CHANNEL STREQUAL "qt")
    set(_display_version "Sally ${SAL_VERSION}-qt")
  else()
    set(_display_version "Sally ${SAL_VERSION}-qt-${SAL_CHANNEL}")
  endif()
endif()

file(WRITE "${SAL_BUNDLE}/sally-qt" [=[#!/usr/bin/env bash
set -e
here="$(cd "$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")" && pwd)"
libs="$here/lib"
if [ -d "$here/lib/compat" ]; then
    # Use the bundled C++ runtime only when the host has no system libstdc++.so.6
    if ! { /sbin/ldconfig -p 2>/dev/null || ldconfig -p 2>/dev/null || true; } | grep -q 'libstdc++\.so\.6 '; then
        libs="$libs:$here/lib/compat"
    fi
fi
# Save original values so spawned terminals/openers get the host environment back
# (sally/src/common/ExternalEnvironment.h).
for name in LD_LIBRARY_PATH QT_PLUGIN_PATH QT_QPA_PLATFORM; do
    if [ -z "$(printenv "SALLY_DROP_ORIGINAL_$name" 2>/dev/null)" ]; then
        if [ -n "${!name+set}" ]; then
            export "SALLY_DROP_ORIGINAL_$name=set:${!name}"
        else
            export "SALLY_DROP_ORIGINAL_$name=unset"
        fi
    fi
done
export LD_LIBRARY_PATH="$libs${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
export QT_PLUGIN_PATH="$here/Qt6/plugins"
if [ -z "${QT_QPA_PLATFORM:-}" ]; then
    if [ -n "${DISPLAY:-}" ]; then
        export QT_QPA_PLATFORM=xcb
    elif [ -n "${WAYLAND_DISPLAY:-}" ]; then
        export QT_QPA_PLATFORM=wayland
    fi
fi
exec "$here/bin/sally-qt" "$@"
]=])

execute_process(COMMAND chmod +x "${SAL_BUNDLE}/sally-qt" RESULT_VARIABLE _chmod_rc)
if(NOT _chmod_rc EQUAL 0)
  message(FATAL_ERROR "sal_linux_bundle.cmake: chmod +x failed (${_chmod_rc})")
endif()

file(WRITE "${SAL_BUNDLE}/README.txt" "${_display_version} (Linux)

Run:
  ./sally-qt

All bundled plugins and Qt runtime libraries are self-contained inside this folder.
")

message(STATUS "sally-qt-bundle: ${SAL_BUNDLE}")
