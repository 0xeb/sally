# SPDX-FileCopyrightText: 2026 Elias Bachaalany
# SPDX-License-Identifier: GPL-2.0-or-later

find_program(SAL_PLUGIN_CHECK_PYTHON NAMES python3 python REQUIRED)
set(SAL_PLUGIN_CHECK "${CMAKE_CURRENT_LIST_DIR}/scripts/verify-bundled-plugins.py")

function(sal_check_bundled_plugins target directory platform)
  add_custom_command(TARGET ${target} POST_BUILD
    COMMAND "${SAL_PLUGIN_CHECK_PYTHON}" -B "${SAL_PLUGIN_CHECK}"
      --plugins "${directory}" --platform "${platform}" ${ARGN}
    VERBATIM)
endfunction()
