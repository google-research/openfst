# Copyright 2026 The OpenFst Authors.
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
#     http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.

# Canonical OpenFst CMake helper macros. Centralizes library declaration and
# universal namespaced target aliasing.

function(fst_add_library TARGET_NAME)
  # Delegate to built-in add_library supporting exact signature.
  add_library(${ARGV})

  # Derive lowercase imported target name. Internally, OpenFst prefixes
  # extension modules with 'fst' (e.g., fstfar, fstngram), but external
  # consumers expect prefix-stripped target names (e.g., openfst::far). Below we
  # strip the redundant leading 'fst' while preserving the core 'fst' library.
  set(EXPORT_NAME "")
  if(TARGET_NAME STREQUAL "fst")
    set(EXPORT_NAME "fst")
  elseif(TARGET_NAME STREQUAL "fstscript")
    set(EXPORT_NAME "fstscript")
  elseif(TARGET_NAME MATCHES "^fst(.+)$")
    set(EXPORT_NAME "${CMAKE_MATCH_1}")
  else()
    set(EXPORT_NAME "${TARGET_NAME}")
  endif()

  # Set matching installed EXPORT_NAME and in-tree ALIAS.
  if(NOT
     EXPORT_NAME
     STREQUAL
     ""
  )
    set_target_properties(
      ${TARGET_NAME}
      PROPERTIES EXPORT_NAME ${EXPORT_NAME}
    )
    add_library(openfst::${EXPORT_NAME} ALIAS ${TARGET_NAME})
  endif()
endfunction()

# Links `TARGET` against one or more OpenFst libraries with whole-archive /
# no-as-needed semantics so self-registering FST types (e.g. `fst-types.cc`,
# `fstphi-fst`, `fstlinear_*`) are retained by the linker even when no symbols
# from those libraries are explicitly referenced at compile time.
#
# TODO: Around 2027-05-01, when the CMake minimum version can be bumped
# to 3.24 (per
# https://github.com/google/oss-policies-info/blob/main/foundational-cxx-support-matrix.md),
# drop the CMake < 3.24 static fallbacks below and use
# `$<LINK_LIBRARY:WHOLE_ARCHIVE,...>` unconditionally for static builds.
function(fst_link_always TARGET)
  if(NOT ARGN)
    return()
  endif()
  if(BUILD_SHARED_LIBS)
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
      target_link_libraries(${TARGET} PRIVATE -Wl,--no-as-needed ${ARGN}
                                              -Wl,--as-needed
      )
    else()
      target_link_libraries(${TARGET} PRIVATE ${ARGN})
    endif()
  elseif(CMAKE_VERSION VERSION_GREATER_EQUAL "3.24"
         AND (CMAKE_CXX_LINK_LIBRARY_USING_WHOLE_ARCHIVE_SUPPORTED
              OR CMAKE_LINK_LIBRARY_USING_WHOLE_ARCHIVE_SUPPORTED)
  )
    list(
      JOIN
      ARGN
      ","
      _whole_archive_libs
    )
    target_link_libraries(
      ${TARGET} PRIVATE "$<LINK_LIBRARY:WHOLE_ARCHIVE,${_whole_archive_libs}>"
    )
  elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_link_libraries(${TARGET} PRIVATE -Wl,--whole-archive ${ARGN}
                                            -Wl,--no-whole-archive
    )
  elseif(APPLE)
    # Apple ld64 has no paired `--whole-archive`/`--no-whole-archive`; each
    # archive requires its own `-force_load` while still listing `${LIB}` so
    # CMake preserves build order and transitive PUBLIC dependencies.
    foreach(LIB IN LISTS ARGN)
      target_link_libraries(${TARGET}
                            PRIVATE "-Wl,-force_load,$<TARGET_FILE:${LIB}>"
                                    ${LIB}
      )
    endforeach()
  else()
    target_link_libraries(${TARGET} PRIVATE ${ARGN})
  endif()
endfunction()
