# Desktop only. Explicit, prebuilt SDKs (including release jobs) take priority.
option(BENNUGD_AUTO_BUILD "Build missing desktop BennuGD tools" ON)
string(TOLOWER "${CMAKE_SYSTEM_NAME}" runtime_platform)
if(APPLE)
  set(runtime_platform macos)
endif()
set(local_tools "${CMAKE_CURRENT_SOURCE_DIR}/build-tools/bennu-${runtime_platform}")
if(BENNUGD_AUTO_BUILD AND (NOT BENNUGD_TOOLS_DIR OR BENNUGD_TOOLS_DIR STREQUAL local_tools))
  set(BENNUGD_TOOLS_DIR "${local_tools}")
  # A cheap build-time check also repairs a missing executable without a
  # reconfigure. Do not make clean delete an existing user-built toolchain.
  set(runtime_stamp "${CMAKE_CURRENT_BINARY_DIR}/bennu-tools.stamp")
  add_custom_target(bennu_tools
    BYPRODUCTS "${runtime_stamp}"
    COMMAND "${CMAKE_COMMAND}" "-Dplatform=${runtime_platform}"
            "-Dsuffix=${CMAKE_EXECUTABLE_SUFFIX}"
            "-Dstamp=${runtime_stamp}"
            "-Dout=${BENNUGD_TOOLS_DIR}"
            -P "${CMAKE_CURRENT_LIST_DIR}/EnsureBennuTools.cmake"
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    USES_TERMINAL VERBATIM)
  add_dependencies(ide bennu_tools)
else()
  if(BENNUGD_TOOLS_DIR)
    set(local_tools "${BENNUGD_TOOLS_DIR}")
  endif()
  foreach(tool bgdc bgdi bgdi-debug bgdi-dap)
    if(NOT EXISTS "${local_tools}/${tool}${CMAKE_EXECUTABLE_SUFFIX}")
      if(BENNUGD_TOOLS_DIR)
        message(FATAL_ERROR "Missing desktop tool: ${tool} in ${local_tools}")
      endif()
      # Opted out without a complete local SDK. Allow normal PATH lookup.
      return()
    endif()
  endforeach()
  set(BENNUGD_TOOLS_DIR "${local_tools}")
endif()
