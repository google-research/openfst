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

// Adaptor for ArcIterator to the STL-style iterator interface.
//
// The iterator returned by ArcRange<F>::begin() and ArcRange<F>::end() is a
// random-access iterator.
//
// GetArcs(fst, state) can be used to create an ArcRange object. The type
// information is deduced from the arguments.
//
// ArcRange can be used for range-based for loops; e.g.
//   for (const auto& arc : GetArcs(fst, state))
//
// Or for using STL algorithms; e.g.
//   auto arc_range = GetArcs(fst, state);
//   std::find_if(arc_range.begin(), arc_range.end(),
//                [](const StdArc& a) { return a.olabel == 42; });

#ifndef OPENFST_LIB_ARC_RANGE_H_
#define OPENFST_LIB_ARC_RANGE_H_

#include <cstddef>
#include <cstdint>
#include <iterator>
#include <limits>
#include <memory>
#include <type_traits>
#include <utility>

#include "absl/base/macros.h"
#include "absl/types/span.h"
#include "openfst/lib/cache.h"
#include "openfst/lib/fst-decl.h"
#include "openfst/lib/fst.h"

namespace fst {
namespace internal {

// Provides a random access iterator interface for an ArcIterator.
// Uses a shared ArcIterator object, see comments for ArcRange below.
template <class ArcIter_>
class ArcRangeIterator {
 public:
  using ArcIter = ArcIter_;
  // As ArcIter::Arc is not always defined, find the Arc type from the return
  // value of ArcIter::Value().
  using value_type = std::decay_t<decltype(std::declval<ArcIter>().Value())>;
  using difference_type = std::ptrdiff_t;
  using pointer = const value_type*;
  using reference = const value_type&;
  using iterator_category = std::random_access_iterator_tag;

  ArcRangeIterator(std::shared_ptr<ArcIter> arcs, difference_type pos)
      : arcs_(std::move(arcs)), pos_(pos) {}

  ArcRangeIterator(const ArcRangeIterator& other, difference_type pos)
      : arcs_(other.arcs_), pos_(pos) {}

  ArcRangeIterator& operator++() {
    ++pos_;
    return *this;
  }

  ArcRangeIterator operator++(int /* unused */) {
    ArcRangeIterator tmp = *this;
    ++pos_;
    return tmp;
  }

  ArcRangeIterator& operator--() {
    --pos_;
    return *this;
  }

  ArcRangeIterator operator--(int /* unsed */) {
    ArcRangeIterator tmp = *this;
    --pos_;
    return tmp;
  }

  ArcRangeIterator& operator+=(difference_type d) {
    pos_ += d;
    return *this;
  }

  ArcRangeIterator& operator-=(difference_type d) {
    pos_ -= d;
    return *this;
  }

  reference operator*() const {
    ABSL_HARDENING_ASSERT(pos_ >= 0);
    arcs_->Seek(static_cast<size_t>(pos_));
    ABSL_HARDENING_ASSERT(!arcs_->Done());
    return arcs_->Value();
  }

  pointer operator->() const {
    ABSL_HARDENING_ASSERT(pos_ >= 0);
    arcs_->Seek(static_cast<size_t>(pos_));
    ABSL_HARDENING_ASSERT(!arcs_->Done());
    return &arcs_->Value();
  }

  reference operator[](difference_type d) const {
    if (d >= 0) {
      ABSL_HARDENING_ASSERT(pos_ <=
                            std::numeric_limits<difference_type>::max() - d);
    } else {
      ABSL_HARDENING_ASSERT(pos_ >=
                            std::numeric_limits<difference_type>::min() - d);
    }
    const difference_type target = pos_ + d;
    ABSL_HARDENING_ASSERT(target >= 0);
    arcs_->Seek(static_cast<size_t>(target));
    ABSL_HARDENING_ASSERT(!arcs_->Done());
    return arcs_->Value();
  }

  difference_type position() const { return pos_; }

 private:
  std::shared_ptr<ArcIter> arcs_;
  difference_type pos_;
};

template <class T>
bool operator==(const ArcRangeIterator<T>& a, const ArcRangeIterator<T>& b) {
  return a.position() == b.position();
}

template <class T>
bool operator!=(const ArcRangeIterator<T>& a, const ArcRangeIterator<T>& b) {
  return a.position() != b.position();
}

template <class T>
ArcRangeIterator<T> operator+(const ArcRangeIterator<T>& it,
                              typename ArcRangeIterator<T>::difference_type d) {
  return ArcRangeIterator<T>(it, it.position() + d);
}

template <class T>
ArcRangeIterator<T> operator-(const ArcRangeIterator<T>& it,
                              typename ArcRangeIterator<T>::difference_type d) {
  return ArcRangeIterator<T>(it, it.position() - d);
}

template <class T>
typename ArcRangeIterator<T>::difference_type operator-(
    const ArcRangeIterator<T>& a, const ArcRangeIterator<T>& b) {
  return a.position() - b.position();
}

template <class T>
bool operator<(const ArcRangeIterator<T>& a, const ArcRangeIterator<T>& b) {
  return a.position() < b.position();
}

template <class T>
bool operator>(const ArcRangeIterator<T>& a, const ArcRangeIterator<T>& b) {
  return a.position() > b.position();
}

template <class T>
bool operator<=(const ArcRangeIterator<T>& a, const ArcRangeIterator<T>& b) {
  return a.position() <= b.position();
}

template <class T>
bool operator>=(const ArcRangeIterator<T>& a, const ArcRangeIterator<T>& b) {
  return a.position() >= b.position();
}

// Used for ArcRange specializations for ArcIterators which have just an array
// of arcs.
template <class F>
class ArcPointerRange {
 public:
  using Arc = typename F::Arc;
  using Iterator = const Arc*;

  ArcPointerRange(const F& fst, typename F::StateId state,
                  uint32_t flags = 0 /* unused */) {
    ArcIteratorData<Arc> data;
    fst.InitArcIterator(state, &data);
    ABSL_HARDENING_ASSERT(data.base == nullptr);
    arcs_ = absl::MakeConstSpan(data.arcs, data.narcs);
    ref_count_ = data.ref_count;
  }

  ArcPointerRange(const ArcPointerRange& other)
      : arcs_(other.arcs_), ref_count_(other.ref_count_) {
    if (ref_count_ != nullptr) ++(*ref_count_);
  }

  ArcPointerRange& operator=(const ArcPointerRange& other) {
    if (this != &other) {
      if (ref_count_ != nullptr) --(*ref_count_);
      arcs_ = other.arcs_;
      ref_count_ = other.ref_count_;
      if (ref_count_ != nullptr) ++(*ref_count_);
    }
    return *this;
  }

  ArcPointerRange(ArcPointerRange&& other) noexcept
      : arcs_(std::exchange(other.arcs_, {})),
        ref_count_(std::exchange(other.ref_count_, nullptr)) {}

  ArcPointerRange& operator=(ArcPointerRange&& other) noexcept {
    if (this != &other) {
      if (ref_count_ != nullptr) --(*ref_count_);
      arcs_ = std::exchange(other.arcs_, {});
      ref_count_ = std::exchange(other.ref_count_, nullptr);
    }
    return *this;
  }

  ~ArcPointerRange() {
    if (ref_count_ != nullptr) --(*ref_count_);
  }

  Iterator begin() const { return arcs_.begin(); }
  Iterator end() const { return arcs_.end(); }

 private:
  absl::Span<const Arc> arcs_;
  int* ref_count_ = nullptr;
};

// ArcRange using ArcRangeIterator. Used for default ArcRange specializations.
template <class F>
class ArcIterRange {
 public:
  using Iterator = ArcRangeIterator<ArcIterator<F>>;

  ArcIterRange(const F& fst, typename F::StateId state)
      : iter_(std::make_shared<ArcIterator<F>>(fst, state)),
        num_arcs_(fst.NumArcs(state)) {}

  ArcIterRange(const F& fst, typename F::StateId state, uint32_t arc_iter_flags)
      : ArcIterRange(fst, state) {
    iter_->SetFlags(arc_iter_flags, arc_iter_flags);
  }

  Iterator begin() { return Iterator(iter_, 0); }
  Iterator end() {
    ABSL_HARDENING_ASSERT(
        num_arcs_ <=
        static_cast<size_t>(std::numeric_limits<std::ptrdiff_t>::max()));
    return Iterator(iter_, static_cast<std::ptrdiff_t>(num_arcs_));
  }

 private:
  std::shared_ptr<ArcIterator<F>> iter_;
  const size_t num_arcs_;
};

// Selects either ArcIterRange or ArcPointerRange depending on the FST type.
template <class F, class Enable = void>
struct ArcRangeSelector {
  using Type = ArcIterRange<F>;
};

// VectorFst uses the ArcPointerRange.
template <class A>
struct ArcRangeSelector<VectorFst<A>> {
  using Type = ArcPointerRange<VectorFst<A>>;
};

// ConstFst uses the ArcPointerRange.
template <class A>
struct ArcRangeSelector<ConstFst<A>> {
  using Type = ArcPointerRange<ConstFst<A>>;
};

// Uses ArcPointerRange if ArcIterator<F> is derived from CacheArcIterator.
template <class F>
struct ArcRangeSelector<
    F, std::enable_if_t<
           std::is_base_of_v<CacheArcIterator<F>, ArcIterator<F>>>> {
  using Type = ArcPointerRange<F>;
};
}  // namespace internal

// Adapts an ArcIterator to a pair of STL-style iterators.
// Provides begin() and end() for range-based loops.
// The ArcRange and its ArcRange::Iterator objects are not thread-safe. They may
// access a shared ArcIterator object.
template <class F>
class ArcRange : public internal::ArcRangeSelector<F>::Type {
  using Base = typename internal::ArcRangeSelector<F>::Type;

 public:
  using typename Base::Iterator;

  ArcRange(const F& fst, typename F::StateId state) : Base(fst, state) {}

  ArcRange(const F& fst, typename F::StateId state, uint32_t arc_iter_flags)
      : Base(fst, state, arc_iter_flags) {}
};

// Returns an ArcRange object for the arcs of the given fst and state.
template <class F>
ArcRange<F> GetArcs(const F& fst, typename F::StateId state) {
  return ArcRange<F>(fst, state);
}

}  // namespace fst

#endif  // OPENFST_LIB_ARC_RANGE_H_
