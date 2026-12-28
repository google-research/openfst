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

// See www.openfst.org for extensive documentation on this weighted
// finite-state transducer library.
//
// Union-find algorithm for dense sets of non-negative integers, implemented
// using disjoint tree forests with rank heuristics and path compression.

#ifndef OPENFST_LIB_UNION_FIND_H_
#define OPENFST_LIB_UNION_FIND_H_

#include <cstddef>
#include <limits>
#include <numeric>
#include <type_traits>
#include <vector>

#include "absl/base/macros.h"

namespace fst {

// Union-Find algorithm for dense sets of non-negative integers.
template <class T>
class UnionFind {
 public:
  // Creates a disjoint set forest for the range [0; max); 'fail' is a value
  // indicating that an element hasn't been initialized using MakeSet(...).
  // The upper bound of the range can be reset (increased) using MakeSet(...).
  UnionFind(T max, T fail) : fail_(fail) {
    if constexpr (std::is_signed_v<T>) {
      ABSL_HARDENING_ASSERT(max >= 0);
      if (max < 0) return;
    }
    if constexpr (sizeof(T) > sizeof(size_t)) {
      ABSL_HARDENING_ASSERT(static_cast<std::make_unsigned_t<T>>(max) <=
                            std::numeric_limits<size_t>::max());
      if (static_cast<std::make_unsigned_t<T>>(max) >
          std::numeric_limits<size_t>::max()) {
        return;
      }
    }
    const size_t n = static_cast<size_t>(max);
    parent_.assign(n, fail);
    rank_.resize(n);
  }

  // Finds the representative of the set 'item' belongs to, performing path
  // compression if necessary.
  T FindSet(T item) {
    if constexpr (std::is_signed_v<T>) {
      if (item < 0) return fail_;
    }
    if (static_cast<std::make_unsigned_t<T>>(item) >= parent_.size() ||
        item == fail_ || parent_[static_cast<size_t>(item)] == fail_) {
      return fail_;
    }
    T root = item;
    while (root != parent_[static_cast<size_t>(root)]) {
      root = parent_[static_cast<size_t>(root)];
    }
    while (item != parent_[static_cast<size_t>(item)]) {
      T parent = parent_[static_cast<size_t>(item)];
      parent_[static_cast<size_t>(item)] = root;
      item = parent;
    }
    return root;
  }

  // Creates the (destructive) union of the sets x and y belong to.
  void Union(T x, T y) { Link(FindSet(x), FindSet(y)); }

  // Initialization of an element: creates a singleton set containing 'item'.
  // The range [0; max) is reset if item >= max.
  T MakeSet(T item) {
    if constexpr (std::is_signed_v<T>) {
      ABSL_HARDENING_ASSERT(item >= 0);
      if (item < 0) return fail_;
    }
    if constexpr (sizeof(T) >= sizeof(size_t)) {
      ABSL_HARDENING_ASSERT(static_cast<std::make_unsigned_t<T>>(item) <
                            std::numeric_limits<size_t>::max());
      if (static_cast<std::make_unsigned_t<T>>(item) >=
          std::numeric_limits<size_t>::max()) {
        return fail_;
      }
    }
    const size_t idx = static_cast<size_t>(item);
    if (idx >= parent_.size()) {
      // New value in parent_ should be initialized to fail_.
      constexpr size_t kMaxSize = std::numeric_limits<size_t>::max();
      const size_t nitem =
          idx == 0 ? 2 : (idx <= kMaxSize / 2 ? 2 * idx : idx + 1);
      parent_.resize(nitem, fail_);
      rank_.resize(nitem);
    }
    parent_[idx] = item;
    return item;
  }

  // Initialization of all elements starting from 0 to max - 1 to distinct sets.
  void MakeAllSet(T max) {
    if constexpr (std::is_signed_v<T>) {
      ABSL_HARDENING_ASSERT(max >= 0);
      if (max < 0) return;
    }
    if constexpr (sizeof(T) > sizeof(size_t)) {
      ABSL_HARDENING_ASSERT(static_cast<std::make_unsigned_t<T>>(max) <=
                            std::numeric_limits<size_t>::max());
      if (static_cast<std::make_unsigned_t<T>>(max) >
          std::numeric_limits<size_t>::max()) {
        return;
      }
    }
    const size_t n = static_cast<size_t>(max);
    parent_.resize(n);
    std::iota(parent_.begin(), parent_.end(), T{0});
    rank_.assign(n, 0);
  }

  // For testing only.
  const T& Parent(const T& x) const {
    if constexpr (std::is_signed_v<T>) {
      ABSL_HARDENING_ASSERT(x >= 0);
    }
    ABSL_HARDENING_ASSERT(static_cast<std::make_unsigned_t<T>>(x) <
                          parent_.size());
    return parent_[static_cast<size_t>(x)];
  }

 private:
  // Links trees rooted in 'x' and 'y'.
  void Link(T x, T y) {
    ABSL_HARDENING_ASSERT(x != fail_ && y != fail_);
    if (x == fail_ || y == fail_ || x == y) return;
    const size_t ux = static_cast<size_t>(x);
    const size_t uy = static_cast<size_t>(y);
    if (rank_[ux] > rank_[uy]) {
      parent_[uy] = x;
    } else {
      parent_[ux] = y;
      if (rank_[ux] == rank_[uy]) {
        ++rank_[uy];
      }
    }
  }

  UnionFind(const UnionFind&) = delete;

  UnionFind& operator=(const UnionFind&) = delete;

  std::vector<T> parent_;  // Parent nodes.
  std::vector<int> rank_;  // Rank of an element = min. depth in tree.
  T fail_;                 // Value indicating lookup failure.
};

}  // namespace fst

#endif  // OPENFST_LIB_UNION_FIND_H_
