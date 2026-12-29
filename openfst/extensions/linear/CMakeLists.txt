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

fst_add_library(fstlinearscript linearscript.cc)
set_target_properties(
  fstlinearscript
  PROPERTIES SOVERSION ${OPENFST_SOVERSION}
)

target_include_directories(
  fstlinearscript PUBLIC $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}>
                         $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
)
target_link_libraries(
  fstlinearscript
  PUBLIC fst
         fstscript
         absl::core_headers
         absl::log
         absl::flags
         absl::span
         absl::strings
)

fst_add_library(fstlinear_tagger_fst linear-tagger-fst.cc)
set_target_properties(
  fstlinear_tagger_fst
  PROPERTIES SOVERSION ${OPENFST_SOVERSION}
)
target_link_libraries(fstlinear_tagger_fst PUBLIC fst)

fst_add_library(fstlinear_classifier_fst linear-classifier-fst.cc)
set_target_properties(
  fstlinear_classifier_fst
  PROPERTIES SOVERSION ${OPENFST_SOVERSION}
)
target_link_libraries(fstlinear_classifier_fst PUBLIC fst)

if(OPENFST_ENABLE_BIN)
  add_library(fstlinear-main STATIC fstlinear-main.cc)
  target_link_libraries(
    fstlinear-main
    PUBLIC fstlinearscript
           absl::flags
           absl::log
           absl::span
  )

  add_executable(fstlinear fstlinear.cc)
  # Force-link fst so static builds retain the FST type registrations in
  # fst-types.cc.
  target_link_libraries(
    fstlinear
    PRIVATE ${OPENFST_ALWAYS_LINK_START}
            fst
            ${OPENFST_ALWAYS_LINK_END}
            fstlinear-main
  )

  add_library(fstloglinearapply-main STATIC fstloglinearapply-main.cc)
  target_link_libraries(fstloglinearapply-main PUBLIC fst absl::flags absl::log)

  add_executable(fstloglinearapply fstloglinearapply.cc)

  # Force-link the linear tagger/classifier FST libraries and fst so their FST
  # type registrations are retained when reading models with Fst::Read.
  target_link_libraries(
    fstloglinearapply
    PRIVATE ${OPENFST_ALWAYS_LINK_START}
            fstlinear_tagger_fst
            fstlinear_classifier_fst
            fst
            ${OPENFST_ALWAYS_LINK_END}
            fstloglinearapply-main
  )

  openfst_install(TARGETS fstlinear fstloglinearapply
                  RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
  )
endif()

openfst_install(
  TARGETS fstlinearscript fstlinear_tagger_fst fstlinear_classifier_fst
  EXPORT OpenFstTargets
  DESTINATION ${CMAKE_INSTALL_LIBDIR}
)

set(LINEAR_HEADERS
    linear-fst-data-builder.h
    linear-fst-data.h
    linear-fst.h
    linearscript.h
    loglinear-apply.h
    trie.h
)

openfst_install(
  FILES ${LINEAR_HEADERS}
  DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/openfst/extensions/linear
)

if(OPENFST_BUILD_TESTS)
  include(GoogleTest)

  add_executable(linear-fst-data_test linear-fst-data_test.cc)
  set_target_properties(
    linear-fst-data_test
    PROPERTIES
      CROSSCOMPILING_EMULATOR
        "${PROJECT_SOURCE_DIR}/scripts/run_with_test_tmpdir.sh"
  )
  target_link_libraries(
    linear-fst-data_test
    PRIVATE ${OPENFST_ALWAYS_LINK_START}
            fst
            ${OPENFST_ALWAYS_LINK_END}
            test_main
            absl::flags
            absl::flags_reflection
            absl::log
  )
  gtest_discover_tests(
    linear-fst-data_test
    WORKING_DIRECTORY "${PROJECT_BINARY_DIR}"
  )

  add_executable(linear-fst_test linear-fst_test.cc)
  set_target_properties(
    linear-fst_test
    PROPERTIES
      CROSSCOMPILING_EMULATOR
        "${PROJECT_SOURCE_DIR}/scripts/run_with_test_tmpdir.sh"
  )
  target_link_libraries(
    linear-fst_test
    PRIVATE ${OPENFST_ALWAYS_LINK_START}
            fstlinear_tagger_fst
            fstlinear_classifier_fst
            fst
            ${OPENFST_ALWAYS_LINK_END}
            test_main
  )
  gtest_discover_tests(
    linear-fst_test
    WORKING_DIRECTORY "${PROJECT_BINARY_DIR}"
  )

  add_executable(loglinear_apply_test loglinear_apply_test.cc)
  set_target_properties(
    loglinear_apply_test
    PROPERTIES
      CROSSCOMPILING_EMULATOR
        "${PROJECT_SOURCE_DIR}/scripts/run_with_test_tmpdir.sh"
  )
  target_link_libraries(
    loglinear_apply_test
    PRIVATE ${OPENFST_ALWAYS_LINK_START}
            fst
            ${OPENFST_ALWAYS_LINK_END}
            test_main
  )
  gtest_discover_tests(
    loglinear_apply_test
    WORKING_DIRECTORY "${PROJECT_BINARY_DIR}"
  )

  add_executable(trie_test trie_test.cc)
  set_target_properties(
    trie_test
    PROPERTIES
      CROSSCOMPILING_EMULATOR
        "${PROJECT_SOURCE_DIR}/scripts/run_with_test_tmpdir.sh"
  )
  target_link_libraries(
    trie_test
    PRIVATE ${OPENFST_ALWAYS_LINK_START}
            fst
            ${OPENFST_ALWAYS_LINK_END}
            test_main
            absl::strings
            absl::flat_hash_map
  )
  gtest_discover_tests(
    trie_test
    WORKING_DIRECTORY "${PROJECT_BINARY_DIR}"
  )
endif()
