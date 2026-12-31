// Copyright 2026 The OpenFst Authors.
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

// This header file defines a set of macros for checking the presence of
// compiler and platform features. Such macros are used to produce portable
// code based on the presence or lack of a given feature.

#ifndef OPENFST_LIB_PORT_H_
#define OPENFST_LIB_PORT_H_

#if defined(__clang__)
#define FST_LTO_VISIBILITY_PUBLIC [[clang::lto_visibility_public]]
#else
#define FST_LTO_VISIBILITY_PUBLIC
#endif

// Hints that a boolean branch condition is unpredictable (~50/50) so compilers
// that support `__builtin_unpredictable` prefer branchless selection (e.g.,
// conditional moves) over speculative branches.
#if defined(__has_builtin)
#if __has_builtin(__builtin_unpredictable)
#define FST_UNPREDICTABLE(x) __builtin_unpredictable(x)
#endif
#endif
#ifndef FST_UNPREDICTABLE
#define FST_UNPREDICTABLE(x) (x)
#endif

#endif  // OPENFST_LIB_PORT_H_
