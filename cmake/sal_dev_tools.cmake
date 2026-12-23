# Optional developer tools for Sally.
# These targets are intentionally excluded from the default build and release packaging.

include_guard(GLOBAL)

if(NOT WIN32)
  return()
endif()

set(SAL_DEVTOOLS_OUTPUT_DIR "${SAL_OUTPUT_BASE}/$<CONFIG>_${SAL_PLATFORM}/devtools")

function(sal_configure_dev_tool TARGET_NAME)
  set_target_properties(${TARGET_NAME} PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${SAL_DEVTOOLS_OUTPUT_DIR}"
    ARCHIVE_OUTPUT_DIRECTORY "${SAL_DEVTOOLS_OUTPUT_DIR}/lib"
    LIBRARY_OUTPUT_DIRECTORY "${SAL_DEVTOOLS_OUTPUT_DIR}/bin"
  )

  if(MSVC)
    target_compile_options(${TARGET_NAME} PRIVATE /MP /W3 /J)
    target_link_options(${TARGET_NAME} PRIVATE /MANIFEST:NO)
  endif()
endfunction()

# RegParser: standalone registry file parser/dumper built from reglib.
add_executable(regparser EXCLUDE_FROM_ALL
  "${SAL_SRC}/reglib/src/tester.cpp"
  "${SAL_SRC}/reglib/src/regparser.rc"
)
set_target_properties(regparser PROPERTIES OUTPUT_NAME "RegParser")
target_include_directories(regparser PRIVATE "${SAL_SRC}/reglib/src")
target_compile_definitions(regparser PRIVATE
  _CONSOLE
  ${SAL_COMMON_DEFINES}
  $<$<CONFIG:Debug>:${SAL_DEBUG_DEFINES}>
  $<${SAL_IS_RELEASE}:${SAL_RELEASE_DEFINES}>
)
target_link_libraries(regparser PRIVATE reglib sal_platform) # reglib reaches the registry through IRegistry
sal_configure_dev_tool(regparser)
