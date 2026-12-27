# SPDX-FileCopyrightText: 2026 Elias Bachaalany
# SPDX-License-Identifier: GPL-2.0-or-later
find_program(_plugin_python NAMES python3 python REQUIRED)
execute_process(COMMAND "${_plugin_python}" -B
  "${CMAKE_CURRENT_LIST_DIR}/verify-bundled-plugins.py"
  --plugins "${SAL_PACKAGE_PLUGINS}" --platform "${SAL_PACKAGE_PLATFORM}"
  RESULT_VARIABLE _plugin_result)
if(NOT _plugin_result EQUAL 0)
  message(FATAL_ERROR "The package is missing required bundled plugins or their backend")
endif()
