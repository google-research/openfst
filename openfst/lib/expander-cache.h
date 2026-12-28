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
// Cache implementations for ExpanderFst.
//
// Expander caches must expose a State type and a FindOrExpand template method:
//
// class ExpanderCache {
//  public:
//   class State;
//
//   template <Expander>
//   State* FindOrExpander(Expander& expander, StateId id) {
//     if (id is found in cache) return cached_state;
//
//     // Use the provided expander to create a new cached state and cache it.
//     expander.Expand(id, &new_state);
//     insert new_state into cache;
//     return new_state;
//   }
// };
//
// Cache implementations must be copyable and assignable. It is up to the
// implementation whether this means it will discard the contents of the cache,
// copy all of the cache, share some of the cache etc. It is *REQUIRED* that the
// copy and the original be safe to use concurrently; sharing is allowed if the
// cache itself is thread-safe.

#ifndef OPENFST_LIB_EXPANDER_CACHE_H_
#define OPENFST_LIB_EXPANDER_CACHE_H_

#include <cstddef>
#include <cstdint>
#include <deque>
#include <limits>
#include <memory>
#include <utility>
#include <vector>

#include "absl/base/macros.h"
#include "absl/container/flat_hash_map.h"
#include "openfst/lib/fst.h"

namespace fst {

// Stateful allocators can't be used without careful handling in threaded
// contexts, so arbitrary stl allocators aren't supported here.
template <class A>
class SimpleVectorCacheState {
 public:
  using Arc = A;
  using Weight = typename Arc::Weight;
  using StateId = typename Arc::StateId;

  void Reset() {
    final_weight_ = Weight::Zero();
    niepsilons_ = 0;
    noepsilons_ = 0;
    arcs_.clear();
  }

  Weight Final() const { return final_weight_; }

  size_t NumInputEpsilons() const { return niepsilons_; }

  size_t NumOutputEpsilons() const { return noepsilons_; }

  size_t NumArcs() const { return arcs_.size(); }

  const Arc& GetArc(size_t n) const { return arcs_[n]; }

  const Arc* Arcs() const { return arcs_.empty() ? nullptr : &arcs_[0]; }

  void SetFinal(Weight weight) { final_weight_ = weight; }

  void ReserveArcs(size_t n) { arcs_.reserve(n); }

  void AddArc(const Arc& arc) {
    if (arc.ilabel == 0) ++niepsilons_;
    if (arc.olabel == 0) ++noepsilons_;
    arcs_.push_back(arc);
  }

  void AddArc(Arc&& arc) {
    if (arc.ilabel == 0) ++niepsilons_;
    if (arc.olabel == 0) ++noepsilons_;
    arcs_.push_back(std::move(arc));
  }

  int* MutableRefCount() const { return nullptr; }

 private:
  Weight final_weight_ = Weight::Zero();
  size_t niepsilons_ = 0;  // Number of input epsilons.
  size_t noepsilons_ = 0;  // Number of output epsilons.
  std::vector<Arc> arcs_;
};

template <class A>
class NoGcKeepOneExpanderCache {
 public:
  using Arc = A;
  using StateId = typename Arc::StateId;

  // Reference-counted state.
  class State : public SimpleVectorCacheState<Arc> {
   public:
    int* MutableRefCount() { return &ref_count_; }

    void Reset() {
      SimpleVectorCacheState<Arc>::Reset();
      ref_count_ = 0;
    }

   private:
    int ref_count_ = 0;

    friend class NoGcKeepOneExpanderCache;
  };

  NoGcKeepOneExpanderCache() : state_(new State) {}

  NoGcKeepOneExpanderCache(const NoGcKeepOneExpanderCache& copy) {
    *this = copy;
  }

  // Assigning over a cache with live iterators is not supported.
  NoGcKeepOneExpanderCache& operator=(const NoGcKeepOneExpanderCache& copy) {
    if (this != &copy) {
      state_id_ = copy.state_id_;
      if (copy.state_ != nullptr) {
        state_ = std::make_unique<State>(*copy.state_);
        // Active ArcIterators on `copy` point to `copy.state_->ref_count_`, not
        // to this copy's `state_`.
        state_->ref_count_ = 0;
      } else {
        state_ = nullptr;
      }
      cache_.clear();
    }
    return *this;
  }

  template <class Expander>
  State* FindOrExpand(Expander& expander, StateId state_id) {
    // 1. Fast path: requested state is already active.
    if (state_id == state_id_ && state_ != nullptr) {
      return state_.get();
    }

    // 2. Cache the currently active state if it has active references.
    if (state_ != nullptr && state_->ref_count_ > 0) {
      cache_[state_id_] = std::move(state_);
    }

    // 3. Transition to the new state ID.
    state_id_ = state_id;

    // 4. Try retrieving existing state from cache.
    if (auto it = cache_.find(state_id); it != cache_.end()) {
      state_ = std::move(it->second);
      cache_.erase(it);
      return state_.get();
    }

    // 5. Initialize a blank state: reuse existing buffer or allocate new one.
    if (state_ == nullptr) {
      state_ = std::make_unique<State>();
    } else {
      state_->Reset();
    }

    // 6. Compute new state.
    expander.Expand(state_id_, state_.get());
    return state_.get();
  }

  StateId state_id_ = kNoStateId;
  std::unique_ptr<State> state_;
  absl::flat_hash_map<StateId, std::unique_ptr<State>> cache_;
};

template <class A>
class HashExpanderCache {
 public:
  using Arc = A;
  using StateId = typename Arc::StateId;

  using State = SimpleVectorCacheState<Arc>;

  HashExpanderCache() = default;

  HashExpanderCache(const HashExpanderCache& copy) { *this = copy; }

  HashExpanderCache& operator=(const HashExpanderCache& copy) {
    cache_.clear();
    for (const auto& [id, state] : copy.cache_) {
      cache_[id] = std::make_unique<State>(*state);
    }
    return *this;
  }

  ~HashExpanderCache() = default;

  template <class Expander>
  State* FindOrExpand(Expander& expander, StateId state_id) {
    auto [it, inserted] = cache_.emplace(state_id, nullptr);
    if (inserted) {
      it->second = std::make_unique<State>();
      expander.Expand(state_id, it->second.get());
    }
    return it->second.get();
  }

 private:
  absl::flat_hash_map<StateId, std::unique_ptr<State>> cache_;
};

template <class A>
class VectorExpanderCache {
 public:
  using Arc = A;
  using StateId = typename Arc::StateId;

  using State = SimpleVectorCacheState<Arc>;

  VectorExpanderCache() : vec_(0, nullptr) {}

  VectorExpanderCache(const VectorExpanderCache& copy) { *this = copy; }

  VectorExpanderCache& operator=(const VectorExpanderCache& copy) {
    states_.clear();
    vec_.clear();
    vec_.resize(copy.vec_.size());
    for (StateId i = 0; i < copy.vec_.size(); ++i) {
      const auto* state = copy.vec_[i];
      if (state != nullptr) {
        states_.emplace_back(*state);
        vec_[i] = &states_.back();
      }
    }
    return *this;
  }

  // Requires `0 <= state_id < std::numeric_limits<size_t>::max()`.
  template <class Expander>
  State* FindOrExpand(Expander& expander, StateId state_id) {
    ABSL_HARDENING_ASSERT(state_id >= 0);
    ABSL_HARDENING_ASSERT(static_cast<uint64_t>(state_id) <
                          std::numeric_limits<size_t>::max());
    const size_t idx = static_cast<size_t>(state_id);
    if (idx >= vec_.size()) vec_.resize(idx + 1);
    auto** slot = &vec_[idx];
    if (*slot == nullptr) {
      states_.emplace_back();
      *slot = &states_.back();
      expander.Expand(state_id, *slot);
    }
    return *slot;
  }

 private:
  std::deque<State> states_;
  std::vector<State*> vec_;
};

template <class Expander>
using DefaultExpanderCache = VectorExpanderCache<typename Expander::Arc>;

}  // namespace fst
#endif  // OPENFST_LIB_EXPANDER_CACHE_H_
