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
// NgramFst implements a n-gram language model based upon the LOUDS data
// structure. Please refer to "Unary Data Structures for Language Models"
// http://research.google.com/pubs/archive/37218.pdf
//
// While the binary format and bitvector layout match the paper, the runtime
// queries simplify the equations in Sections 3.1-3.2 using LOUDS identities
// (with 0-based exclusive Rank0/Rank1 and 0-based Select0/Select1):
//
// - State IDs vs. node bit offsets (Section 3.1, Eq. 5): The paper represents
//   a tree node by its bit offset i = select1(s) and writes
//   parent(b, i) = select1(rank0(b, i)) while indexing per-state arrays by
//   s = rank1(b, i). Because OpenFst identifies states by s = Rank1(node) with
//   node = Select1(s), Rank0(node) = node - s, and the parent state ID
//   Rank1(Select1(Rank0(node) - 1)) simplifies to Rank0(node) - 1 =
//   node - s - 1 without calling Rank0, Select1, or Rank1 (see BackoffState
//   and SetInstContext).
// - Leaf check (Section 3.1, Eqs. 2-4): Testing b[select0(r) + 1] (Eq. 2) is
//   unnecessary once zeros = Select0s(r) returns both select0(r) and
//   select0(r + 1); the node has children iff zeros.first + 1 < zeros.second.
// - Child and future indexing (Sections 3.1-3.2): For a child or future bit at
//   position p in (zeros.first, zeros.second] where zeros = Select0s(r),
//   exactly r + 1 zeros precede p, so Rank1(p) = p - r - 1. This replaces the
//   Rank1 calls in child lookup (Transition, GetStates) and future offset
//   computation (SetInstFuture, where Rank1(zeros.first + 1) =
//   zeros.first - s).

#ifndef OPENFST_EXTENSIONS_NGRAM_NGRAM_FST_H_
#define OPENFST_EXTENSIONS_NGRAM_NGRAM_FST_H_

#include <sys/types.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <ios>
#include <iostream>
#include <istream>
#include <limits>
#include <memory>
#include <ostream>
#include <queue>
#include <string>
#include <utility>
#include <vector>

#include "absl/base/macros.h"
#include "absl/log/check.h"
#include "absl/log/log.h"
#include "absl/types/span.h"
#include "openfst/extensions/ngram/bitmap-index.h"
#include "openfst/lib/arc-range.h"
#include "openfst/lib/arcsort.h"
#include "openfst/lib/expanded-fst.h"
#include "openfst/lib/file-util.h"
#include "openfst/lib/fst.h"
#include "openfst/lib/mapped-file.h"
#include "openfst/lib/matcher.h"
#include "openfst/lib/properties.h"
#include "openfst/lib/util.h"
#include "openfst/lib/vector-fst.h"

namespace fst {
template <class A>
class NGramFst;
template <class A>
class NGramFstMatcher;

// Instance data containing mutable state for bookkeeping repeated access to
// the same state.
template <class A>
struct NGramFstInst {
  typedef typename A::Label Label;
  typedef typename A::StateId StateId;
  typedef typename A::Weight Weight;
  StateId state_;
  size_t num_futures_;
  size_t offset_;
  size_t node_;
  StateId node_state_;
  std::vector<Label> context_;
  StateId context_state_;
  NGramFstInst()
      : state_(kNoStateId),
        node_state_(kNoStateId),
        context_state_(kNoStateId) {}
};

namespace internal {

// Implementation class for LOUDS based NgramFst interface.
template <class A>
class NGramFstImpl : public FstImpl<A> {
  using FstImpl<A>::SetInputSymbols;
  using FstImpl<A>::SetOutputSymbols;
  using FstImpl<A>::SetType;
  using FstImpl<A>::WriteHeader;

  friend class ArcIterator<NGramFst<A>>;
  friend class NGramFstMatcher<A>;

 public:
  using FstImpl<A>::InputSymbols;
  using FstImpl<A>::SetProperties;
  using FstImpl<A>::Properties;

  typedef A Arc;
  typedef typename A::Label Label;
  typedef typename A::StateId StateId;
  typedef typename A::Weight Weight;

  NGramFstImpl() {
    SetType("ngram");
    SetInputSymbols(nullptr);
    SetOutputSymbols(nullptr);
    SetProperties(kStaticProperties);
  }

  NGramFstImpl(const Fst<A>& fst, std::vector<StateId>* order_out);

  explicit NGramFstImpl(const Fst<A>& fst) : NGramFstImpl(fst, nullptr) {}

  NGramFstImpl(const NGramFstImpl& other) {
    FSTERROR() << "Copying NGramFst Impls is not supported, use safe = false.";
    SetProperties(kError, kError);
  }

  static NGramFstImpl<A>* Read(std::istream& strm, const FstReadOptions& opts) {
    auto impl = std::make_unique<NGramFstImpl<A>>();
    FstHeader hdr;
    if (!impl->ReadHeader(strm, opts, kMinFileVersion, &hdr)) return nullptr;
    uint64_t num_states, num_futures, num_final;
    const size_t offset =
        sizeof(num_states) + sizeof(num_futures) + sizeof(num_final);
    // Peek at num_states and num_futures to see how much more needs to be read.
    strm.read(reinterpret_cast<char*>(&num_states), sizeof(num_states));
    strm.read(reinterpret_cast<char*>(&num_futures), sizeof(num_futures));
    strm.read(reinterpret_cast<char*>(&num_final), sizeof(num_final));
    if (strm.fail()) {
      LOG(ERROR) << "NGramFst::Read: Failed to read header counts";
      return nullptr;
    }
    if (num_states == 0 || num_states > kMaxStates ||
        num_futures > kMaxFutures || num_final > num_states ||
        num_states >
            static_cast<uint64_t>(std::numeric_limits<StateId>::max()) ||
        num_states * 2 + 1 >= (uint64_t{1} << 32) ||
        num_futures + num_states + 1 >= (uint64_t{1} << 32)) {
      LOG(ERROR) << "NGramFst::Read: Invalid size";
      return nullptr;
    }
    size_t size = Storage(num_states, num_futures, num_final);
    if (size == 0 || size < offset) {
      LOG(ERROR) << "NGramFst::Read: Storage size calculation overflowed";
      return nullptr;
    }
    std::unique_ptr<MappedFile> data_region(MappedFile::Allocate(size));
    if (!data_region) {
      LOG(ERROR) << "NGramFst::Read: MappedFile allocation failed";
      return nullptr;
    }
    absl::Span<char> data = data_region->AsMutableSpan<char>();
    // Copy num_states, num_futures and num_final back into data.
    std::memcpy(data.data(), &num_states, sizeof(num_states));
    std::memcpy(data.data() + sizeof(num_states), &num_futures,
                sizeof(num_futures));
    std::memcpy(data.data() + sizeof(num_states) + sizeof(num_futures),
                &num_final, sizeof(num_final));
    strm.read(data.data() + offset, data.size() - offset);
    if (strm.fail()) return nullptr;
    impl->Init(data, std::move(data_region));
    if (impl->Properties(kError)) return nullptr;
    return impl.release();
  }

  bool Write(std::ostream& strm, const FstWriteOptions& opts) const {
    FstHeader hdr;
    hdr.SetStart(Start());
    hdr.SetNumStates(num_states_);
    WriteHeader(strm, opts, kFileVersion, &hdr);
    strm.write(data_.data(), data_.size());
    return !strm.fail();
  }

  StateId Start() const { return start_; }

  Weight Final(StateId state) const {
    ABSL_HARDENING_ASSERT(state >= 0 &&
                          static_cast<uint64_t>(state) < num_states_);
    if (final_index_.Get(state)) {
      return final_probs_[final_index_.Rank1(state)];
    } else {
      return Weight::Zero();
    }
  }

  size_t NumArcs(StateId state, NGramFstInst<A>* inst = nullptr) const {
    ABSL_HARDENING_ASSERT(state >= 0 &&
                          static_cast<uint64_t>(state) < num_states_);
    if (inst == nullptr) {
      const std::pair<size_t, size_t> zeros =
          (state == 0) ? select_root_ : future_index_.Select0s(state);
      return zeros.second - zeros.first - 1;
    }
    SetInstFuture(state, inst);
    return inst->num_futures_ + ((state == 0) ? 0 : 1);
  }

  size_t NumInputEpsilons(StateId state) const {
    ABSL_HARDENING_ASSERT(state >= 0 &&
                          static_cast<uint64_t>(state) < num_states_);
    // State 0 has no parent, thus no backoff.
    if (state == 0) return 0;
    return 1;
  }

  size_t NumOutputEpsilons(StateId state) const {
    return NumInputEpsilons(state);
  }

  StateId NumStates() const { return num_states_; }

  void InitStateIterator(StateIteratorData<A>* data) const {
    data->base = nullptr;
    data->nstates = num_states_;
  }

  // Calculates the required byte storage size for the FST data region.
  // Returns 0 if input counts are invalid (e.g., exceeding kMaxStates or
  // kMaxFutures, or num_final > num_states) or if integer overflow occurs
  // (including exceeding `size_t` max on 32-bit platforms).
  static size_t Storage(uint64_t num_states, uint64_t num_futures,
                        uint64_t num_final) {
    if (num_states == 0 || num_states > kMaxStates ||
        num_futures > kMaxFutures || num_final > kMaxStates) {
      return 0;
    }
    constexpr uint64_t kMaxSize = std::numeric_limits<size_t>::max();
    auto add_checked = [](uint64_t& total, uint64_t delta) {
      if (delta > kMaxSize - total) return false;
      total += delta;
      return true;
    };
    auto mul_add_checked = [&add_checked](uint64_t& total, uint64_t count,
                                          size_t elem_size) {
      if (elem_size == 0) return true;
      if (count > kMaxSize / elem_size) return false;
      return add_checked(total, count * elem_size);
    };
    // Compute bitmap word counts in uint64_t so 32-bit size_t does not
    // truncate large bit counts before StorageSize.
    auto storage_words = [](uint64_t num_bits) -> uint64_t {
      return (num_bits >> BitmapIndex::kStorageLogBitSize) +
             ((num_bits & (BitmapIndex::kStorageBitSize - 1)) != 0);
    };
    uint64_t offset =
        sizeof(num_states) + sizeof(num_futures) + sizeof(num_final);
    if (!mul_add_checked(offset, storage_words(num_states * 2 + 1),
                         sizeof(uint64_t)) ||
        !mul_add_checked(offset, storage_words(num_futures + num_states + 1),
                         sizeof(uint64_t)) ||
        !mul_add_checked(offset, storage_words(num_states), sizeof(uint64_t)) ||
        !mul_add_checked(offset, num_states + 1, sizeof(Label)) ||
        !mul_add_checked(offset, num_futures, sizeof(Label))) {
      return 0;
    }
    // Pad for alignment, see
    // http://en.wikipedia.org/wiki/Data_structure_alignment#Computing_padding
    if (!add_checked(offset, sizeof(Weight) - 1)) {
      return 0;
    }
    offset &= ~(uint64_t{sizeof(Weight)} - 1);
    if (!mul_add_checked(offset, num_states + 1, sizeof(Weight)) ||
        !mul_add_checked(offset, num_final, sizeof(Weight)) ||
        !mul_add_checked(offset, num_futures + 1, sizeof(Weight))) {
      return 0;
    }
    return static_cast<size_t>(offset);
  }

  void SetInstFuture(StateId state, NGramFstInst<A>* inst) const {
    ABSL_HARDENING_ASSERT(state >= 0 &&
                          static_cast<uint64_t>(state) < num_states_);
    if (inst->state_ != state) {
      inst->state_ = state;
      const std::pair<size_t, size_t> zeros = future_index_.Select0s(state);
      ABSL_HARDENING_ASSERT(zeros.second > zeros.first);
      ABSL_HARDENING_ASSERT(zeros.first >= static_cast<size_t>(state));
      inst->num_futures_ = zeros.second - zeros.first - 1;
      // The future bitmap is a leading zero followed, per state, by a run of
      // ones (one per future) and a terminating zero. zeros.first is the
      // state-th zero, so state + 1 zeros precede position zeros.first + 1:
      // Rank1(zeros.first + 1) == zeros.first - state.
      inst->offset_ = zeros.first - state;
    }
  }

  void SetInstNode(NGramFstInst<A>* inst) const {
    ABSL_HARDENING_ASSERT(inst->state_ >= 0 &&
                          static_cast<uint64_t>(inst->state_) < num_states_);
    if (inst->node_state_ != inst->state_) {
      inst->node_state_ = inst->state_;
      inst->node_ = context_index_.Select1(inst->state_);
    }
  }

  void SetInstContext(NGramFstInst<A>* inst) const {
    SetInstNode(inst);
    if (inst->context_state_ != inst->state_) {
      inst->context_state_ = inst->state_;
      inst->context_.clear();
      // Walks up the context trie. Each node comes from Select1(rank1), so
      // Rank1(node) == rank1 and does not need to be recomputed.
      size_t node = inst->node_;
      size_t rank1 = inst->state_;
      while (node != 0) {
        ABSL_HARDENING_ASSERT(node > rank1);
        const size_t rank0 = node - rank1;
        ABSL_HARDENING_ASSERT(rank0 > 0 && rank0 - 1 < rank1);
        inst->context_.push_back(context_words_[rank1]);
        rank1 = rank0 - 1;
        node = context_index_.Select1(rank1);
      }
    }
  }

  // Returns the backoff state of inst.state_, i.e., the parent of its node in
  // the context trie. Requires SetInstNode(inst) and inst.state_ > 0.
  StateId BackoffState(const NGramFstInst<A>& inst) const {
    ABSL_HARDENING_ASSERT(inst.node_state_ == inst.state_);
    ABSL_HARDENING_ASSERT(inst.state_ > 0);
    ABSL_HARDENING_ASSERT(inst.node_ > static_cast<size_t>(inst.state_));
    // Rank1(Select1(Rank0(node) - 1)) == Rank0(node) - 1, and
    // Rank0(node) == node - Rank1(node) == node - state.
    return inst.node_ - inst.state_ - 1;
  }

  // Access to the underlying representation.
  absl::Span<const char> GetData() const { return data_; }

  const char* GetData(size_t* data_size) const {
    *data_size = data_.size();
    return data_.data();
  }

  void Init(absl::Span<const char> data,
            std::unique_ptr<MappedFile> data_region);

  void Init(const char* data, std::unique_ptr<MappedFile> data_region);

  const std::vector<Label>& GetContext(StateId s, NGramFstInst<A>* inst) const {
    SetInstFuture(s, inst);
    SetInstContext(inst);
    return inst->context_;
  }

  size_t StorageSize() const {
    return Storage(num_states_, num_futures_, num_final_);
  }

  void GetStates(const std::vector<Label>& context,
                 std::vector<StateId>* states) const;

 private:
  void ResetData() {
    data_region_.reset();
    data_ = {};
    start_ = fst::kNoStateId;
    num_states_ = 0;
    num_futures_ = 0;
    num_final_ = 0;
    select_root_ = {};
    root_children_ = {};
    context_words_ = {};
    future_words_ = {};
    backoff_ = {};
    final_probs_ = {};
    future_probs_ = {};
    context_index_ = {};
    future_index_ = {};
    final_index_ = {};
  }

  StateId Transition(const std::vector<Label>& context, Label future) const;

  // Properties always true for this Fst class.
  static constexpr uint64_t kStaticProperties =
      kAcceptor | kIDeterministic | kODeterministic | kEpsilons | kIEpsilons |
      kOEpsilons | kILabelSorted | kOLabelSorted | kWeighted | kCyclic |
      kInitialAcyclic | kNotTopSorted | kAccessible | kCoAccessible |
      kNotString | kExpanded;
  // Current file format version.
  static constexpr int kFileVersion = 4;
  // Minimum file format version supported.
  static constexpr int kMinFileVersion = 4;
  // We limit component sizes to avoid overflow in intermediate
  // multiplication and summation. The choice of divisor 64 allows
  // headroom for multiplications by sizeof(Arc) members (at most 8)
  // and summation of multiple terms. These are static assertions but
  // also so large as to be impractical.
  static constexpr uint64_t kMaxStates =
      std::numeric_limits<uint64_t>::max() / 64;
  static constexpr uint64_t kMaxFutures =
      std::numeric_limits<uint64_t>::max() / 64;

  std::unique_ptr<MappedFile> data_region_;
  // Non-owning view into `data_region_` (if non-null) or caller-owned memory.
  absl::Span<const char> data_;
  StateId start_ = fst::kNoStateId;
  uint64_t num_states_ = 0;
  uint64_t num_futures_ = 0;
  uint64_t num_final_ = 0;
  std::pair<size_t, size_t> select_root_;
  // Non-owning views into `data_`.
  absl::Span<const Label> root_children_;
  absl::Span<const Label> context_words_;
  absl::Span<const Label> future_words_;
  absl::Span<const Weight> backoff_;
  absl::Span<const Weight> final_probs_;
  absl::Span<const Weight> future_probs_;
  // Uses Select0s and Select1 at runtime (and Get and Rank1 in Init()).
  BitmapIndex context_index_;
  // Uses Select0s.
  BitmapIndex future_index_;
  // Uses Get and Rank1. This wastes space if there are no or few final
  // states, but it's also small. TODO: Look at EliasFanoArray.
  BitmapIndex final_index_;
};

template <typename A>
inline void NGramFstImpl<A>::GetStates(
    const std::vector<Label>& context,
    std::vector<typename A::StateId>* states) const {
  // Uses the same LOUDS identities as Transition: for zeros = Select0s(r),
  // every p in (zeros.first, zeros.second] has Rank1(p) == p - r - 1, and the
  // node with rank r has children iff zeros.second > zeros.first + 1.
  states->clear();
  states->push_back(0);
  if (context.empty()) return;
  typename std::vector<Label>::const_reverse_iterator cit = context.rbegin();
  absl::Span<const Label> children = root_children_;
  auto loc = std::lower_bound(children.begin(), children.end(), *cit);
  if (loc == children.end() || *loc != *cit) return;
  size_t node = 2 + (loc - children.begin());
  // The root has rank 0.
  size_t node_rank = node - 1;
  states->push_back(node_rank);
  if (context.size() == 1) return;
  std::pair<size_t, size_t> zeros = context_index_.Select0s(node_rank);
  size_t first_child = zeros.first + 1;
  if (first_child >= zeros.second || first_child <= node_rank ||
      first_child - node_rank - 1 > context_words_.size()) {
    return;
  }
  ++cit;
  while (cit != context.rend()) {
    const size_t num_node_children = zeros.second - first_child;
    const size_t child_offset = first_child - node_rank - 1;
    ABSL_HARDENING_ASSERT(num_node_children <=
                          context_words_.size() - child_offset);
    children = context_words_.subspan(child_offset, num_node_children);
    loc = std::lower_bound(children.begin(), children.end(), *cit);
    if (loc == children.end() || *loc != *cit) break;
    ++cit;
    node = first_child + (loc - children.begin());
    node_rank = node - node_rank - 1;
    states->push_back(node_rank);
    zeros = context_index_.Select0s(node_rank);
    first_child = zeros.first + 1;
    if (first_child >= zeros.second || first_child <= node_rank ||
        first_child - node_rank - 1 > context_words_.size()) {
      break;
    }
  }
}

}  // namespace internal

/*****************************************************************************/
template <class A>
class NGramFst : public ImplToExpandedFst<internal::NGramFstImpl<A>> {
  using Base = ImplToExpandedFst<internal::NGramFstImpl<A>>;
  friend class ArcIterator<NGramFst<A>>;
  friend class NGramFstMatcher<A>;

 public:
  typedef A Arc;
  typedef typename A::StateId StateId;
  typedef typename A::Label Label;
  typedef typename A::Weight Weight;
  using typename Base::Impl;

  explicit NGramFst(const Fst<A>& dst)
      : Base(std::make_shared<Impl>(dst, nullptr)) {}

  NGramFst(const Fst<A>& fst, std::vector<StateId>* order_out)
      : Base(std::make_shared<Impl>(fst, order_out)) {}

  // Because the NGramFstImpl is a const stateless data structure, there
  // is never a need to do anything beside copy the reference.
  NGramFst(const NGramFst<A>& fst, bool safe = false) : Base(fst, false) {}

  NGramFst() : Base(std::make_shared<Impl>()) {}

  // Non-standard constructors to initialize NGramFst directly from data.
  // Caller maintains ownership of data, which must outlive the NGramFst, be
  // aligned to `alignof(uint64_t)`, `alignof(Label)`, and `alignof(Weight)`,
  // and encode a valid LOUDS context tree (satisfying `s < Select1(s) <= 2 * s`
  // for every state `s`; `Init()` performs O(1) bitmap checks rather than an
  // O(N) per-state `Select1` scan).
  explicit NGramFst(absl::Span<const char> data)
      : Base(std::make_shared<Impl>()) {
    GetMutableImpl()->Init(data, /*data_region=*/nullptr);
  }

  explicit NGramFst(const char* data) : Base(std::make_shared<Impl>()) {
    GetMutableImpl()->Init(data, /*data_region=*/nullptr);
  }

  // Get methods that return the data associated with Init().
  absl::Span<const char> GetData() const { return GetImpl()->GetData(); }

  const char* GetData(size_t* data_size) const {
    return GetImpl()->GetData(data_size);
  }

  const std::vector<Label>& GetContext(StateId s) const {
    return GetImpl()->GetContext(s, &inst_);
  }

  // Consumes as much as possible of context from right to left, returns the
  // the states corresponding to the increasingly conditioned input sequence.
  void GetStates(const std::vector<Label>& context,
                 std::vector<StateId>* state) const {
    return GetImpl()->GetStates(context, state);
  }

  size_t NumArcs(StateId s) const override {
    return GetImpl()->NumArcs(s, &inst_);
  }

  NGramFst<A>* Copy(bool safe = false) const override {
    return new NGramFst(*this, safe);
  }

  static NGramFst<A>* Read(std::istream& strm, const FstReadOptions& opts) {
    Impl* impl = Impl::Read(strm, opts);
    return impl ? new NGramFst<A>(std::shared_ptr<Impl>(impl)) : nullptr;
  }

  static NGramFst<A>* Read(const std::string& source) {
    if (!source.empty()) {
      file::FileInStream strm(source,
                              std::ios_base::in | std::ios_base::binary);
      if (!strm.good()) {
        LOG(ERROR) << "NGramFst::Read: Can't open file: " << source;
        return nullptr;
      }
      return Read(strm, FstReadOptions(source));
    } else {
      SetBinaryMode(stdin);
      return Read(std::cin, FstReadOptions("standard input"));
    }
  }

  bool Write(std::ostream& strm, const FstWriteOptions& opts) const override {
    return GetImpl()->Write(strm, opts);
  }

  bool Write(const std::string& source) const override {
    return Fst<A>::WriteFile(source);
  }

  void InitStateIterator(StateIteratorData<A>* data) const override {
    GetImpl()->InitStateIterator(data);
  }

  inline void InitArcIterator(StateId s,
                              ArcIteratorData<A>* data) const override;

  MatcherBase<A>* InitMatcher(MatchType match_type) const override {
    return new NGramFstMatcher<A>(this, match_type);
  }

  size_t StorageSize() const { return GetImpl()->StorageSize(); }

  static bool HasRequiredProps(const Fst<A>& fst) {
    static const auto props =
        kAcceptor | kIDeterministic | kILabelSorted | kIEpsilons | kAccessible;
    return fst.Properties(props, true) == props;
  }

  static bool HasRequiredStructure(const Fst<A>& fst) {
    if (!HasRequiredProps(fst)) {
      return false;
    }
    typename A::StateId unigram = fst.Start();
    while (true) {  // Follows epsilon arc chain to find unigram state.
      if (unigram == fst::kNoStateId) return false;  // No unigram state.
      typename fst::ArcIterator<Fst<A>> aiter(fst, unigram);
      if (aiter.Done() || aiter.Value().ilabel != 0) break;
      unigram = aiter.Value().nextstate;
      aiter.Next();
    }
    // Other requirement: all states other than unigram an epsilon arc.
    for (fst::StateIterator<Fst<A>> siter(fst); !siter.Done(); siter.Next()) {
      const typename A::StateId& state = siter.Value();
      fst::ArcIterator<Fst<A>> aiter(fst, state);
      if (state != unigram) {
        if (aiter.Done()) return false;
        if (aiter.Value().ilabel != 0) return false;
        aiter.Next();
        if (!aiter.Done() && aiter.Value().ilabel == 0) return false;
      }
    }
    return true;
  }

 private:
  using Base::GetImpl;
  using Base::GetMutableImpl;

  explicit NGramFst(std::shared_ptr<Impl> impl) : Base(std::move(impl)) {}

  mutable NGramFstInst<A> inst_;
};

template <class A>
inline void NGramFst<A>::InitArcIterator(StateId s,
                                         ArcIteratorData<A>* data) const {
  GetImpl()->SetInstFuture(s, &inst_);
  GetImpl()->SetInstNode(&inst_);
  data->base = std::make_unique<ArcIterator<NGramFst<A>>>(*this, s);
}

namespace internal {

template <typename A>
NGramFstImpl<A>::NGramFstImpl(const Fst<A>& fst,
                              std::vector<StateId>* order_out) {
  typedef A Arc;
  typedef typename Arc::Label Label;
  typedef typename Arc::Weight Weight;
  typedef typename Arc::StateId StateId;
  SetType("ngram");
  SetInputSymbols(fst.InputSymbols());
  SetOutputSymbols(fst.OutputSymbols());
  SetProperties(kStaticProperties);

  // Check basic requirements for an OpenGrm language model Fst.
  if (!NGramFst<A>::HasRequiredProps(fst)) {
    FSTERROR() << "NGramFst only accepts OpenGrm language models as input";
    SetProperties(kError, kError);
    return;
  }

  int64_t num_states = CountStates(fst);
  if (num_states > kMaxStates) {
    FSTERROR() << "NGramFst: Fst size exceeds limits";
    SetProperties(kError, kError);
    return;
  }
  std::vector<Label> context(num_states, 0);

  // Find the unigram state by starting from the start state, following
  // epsilons.
  StateId unigram = fst.Start();
  while (true) {
    if (unigram == kNoStateId) {
      FSTERROR() << "Could not identify unigram state";
      SetProperties(kError, kError);
      return;
    }
    ArcIterator<Fst<A>> aiter(fst, unigram);
    if (aiter.Done()) {
      LOG(WARNING) << "Unigram state " << unigram << " has no arcs.";
      break;
    }
    if (aiter.Value().ilabel != 0) break;
    unigram = aiter.Value().nextstate;
  }

  // Each state's context is determined by the subtree it is under from the
  // unigram state.
  std::queue<std::pair<StateId, Label>> label_queue;
  std::vector<bool> visited(num_states);
  // Force an epsilon link to the start state.
  label_queue.push(std::make_pair(fst.Start(), 0));
  for (ArcIterator<Fst<A>> aiter(fst, unigram); !aiter.Done(); aiter.Next()) {
    label_queue.push(
        std::make_pair(aiter.Value().nextstate, aiter.Value().ilabel));
  }
  // investigate states in breadth first fashion to assign context words.
  while (!label_queue.empty()) {
    std::pair<StateId, Label>& now = label_queue.front();
    if (!visited[now.first]) {
      context[now.first] = now.second;
      visited[now.first] = true;
      for (ArcIterator<Fst<A>> aiter(fst, now.first); !aiter.Done();
           aiter.Next()) {
        const Arc& arc = aiter.Value();
        if (arc.ilabel != 0) {
          label_queue.push(std::make_pair(arc.nextstate, now.second));
        }
      }
    }
    label_queue.pop();
  }
  visited.clear();

  // The arc from the start state should be assigned an epsilon to put it
  // in front of the all other labels (which makes Start state 1 after
  // unigram which is state 0).
  context[fst.Start()] = 0;

  // Build the tree of contexts fst by reversing the epsilon arcs from fst.
  VectorFst<Arc> context_fst;
  uint64_t num_final = 0;
  for (int i = 0; i < num_states; ++i) {
    if (fst.Final(i) != Weight::Zero()) {
      ++num_final;
    }
    context_fst.SetFinal(context_fst.AddState(), fst.Final(i));
  }
  context_fst.SetStart(unigram);
  context_fst.SetInputSymbols(fst.InputSymbols());
  context_fst.SetOutputSymbols(fst.OutputSymbols());
  int64_t num_context_arcs = 0;
  int64_t num_futures = 0;
  for (StateIterator<Fst<A>> siter(fst); !siter.Done(); siter.Next()) {
    const StateId& state = siter.Value();
    num_futures += fst.NumArcs(state) - fst.NumInputEpsilons(state);
    ArcIterator<Fst<A>> aiter(fst, state);
    if (!aiter.Done()) {
      const Arc& arc = aiter.Value();
      // this arc goes from state to arc.nextstate, so create an arc from
      // arc.nextstate to state to reverse it.
      if (arc.ilabel == 0) {
        context_fst.AddArc(arc.nextstate, Arc(context[state], context[state],
                                              arc.weight, state));
        num_context_arcs++;
      }
    }
  }
  if (num_futures > kMaxFutures) {
    FSTERROR() << "NGramFstImpl: Fst futures size exceeds limits";
    SetProperties(kError, kError);
    return;
  }

  if (num_context_arcs != context_fst.NumStates() - 1) {
    FSTERROR() << "Number of contexts arcs != number of states - 1";
    SetProperties(kError, kError);
    return;
  }
  if (context_fst.NumStates() != num_states) {
    FSTERROR() << "Number of contexts != number of states";
    SetProperties(kError, kError);
    return;
  }
  int64_t context_props =
      context_fst.Properties(kIDeterministic | kILabelSorted, true);
  if (!(context_props & kIDeterministic)) {
    FSTERROR() << "Input Fst is not structured properly";
    SetProperties(kError, kError);
    return;
  }
  if (!(context_props & kILabelSorted)) {
    ArcSort(&context_fst, ILabelCompare<Arc>());
  }

  uint64_t b64;
  Weight weight;
  Label label = kNoLabel;
  const size_t storage = Storage(num_states, num_futures, num_final);
  if (storage == 0) {
    FSTERROR() << "NGramFst: Storage size calculation failed or overflowed";
    SetProperties(kError, kError);
    return;
  }
  std::unique_ptr<MappedFile> data_region(MappedFile::Allocate(storage));
  absl::Span<char> data = data_region->AsMutableSpan<char>();
  std::memset(data.data(), 0, data.size());
  size_t offset = 0;
  std::memcpy(data.data() + offset, &num_states, sizeof(num_states));
  offset += sizeof(num_states);
  std::memcpy(data.data() + offset, &num_futures, sizeof(num_futures));
  offset += sizeof(num_futures);
  std::memcpy(data.data() + offset, &num_final, sizeof(num_final));
  offset += sizeof(num_final);
  const size_t context_bitmap_words =
      BitmapIndex::StorageSize(num_states * 2 + 1);
  const absl::Span<uint64_t> context_bits(
      reinterpret_cast<uint64_t*>(data.data() + offset), context_bitmap_words);
  offset += context_bitmap_words * sizeof(b64);
  const size_t future_bitmap_words =
      BitmapIndex::StorageSize(num_futures + num_states + 1);
  const absl::Span<uint64_t> future_bits(
      reinterpret_cast<uint64_t*>(data.data() + offset), future_bitmap_words);
  offset += future_bitmap_words * sizeof(b64);
  const size_t final_bitmap_words = BitmapIndex::StorageSize(num_states);
  const absl::Span<uint64_t> final_bits(
      reinterpret_cast<uint64_t*>(data.data() + offset), final_bitmap_words);
  offset += final_bitmap_words * sizeof(b64);
  const absl::Span<Label> context_words(
      reinterpret_cast<Label*>(data.data() + offset), num_states);
  offset += (num_states + 1) * sizeof(label);
  const absl::Span<Label> future_words(
      reinterpret_cast<Label*>(data.data() + offset), num_futures);
  offset += num_futures * sizeof(label);
  offset = (offset + sizeof(weight) - 1) & ~(sizeof(weight) - 1);
  const absl::Span<Weight> backoff(
      reinterpret_cast<Weight*>(data.data() + offset), num_states);
  offset += (num_states + 1) * sizeof(weight);
  const absl::Span<Weight> final_probs(
      reinterpret_cast<Weight*>(data.data() + offset), num_final);
  offset += num_final * sizeof(weight);
  const absl::Span<Weight> future_probs(
      reinterpret_cast<Weight*>(data.data() + offset), num_futures);
  int64_t context_arc = 0, future_arc = 0, context_bit = 0, future_bit = 0,
          final_bit = 0;

  // pseudo-root bits
  BitmapIndex::Set(context_bits, context_bit++);
  ++context_bit;
  context_words[context_arc] = label;
  backoff[context_arc] = Weight::Zero();
  context_arc++;

  ++future_bit;
  if (order_out) {
    order_out->clear();
    order_out->resize(num_states);
  }

  std::queue<StateId> context_q;
  context_q.push(context_fst.Start());
  StateId state_number = 0;
  while (!context_q.empty()) {
    const StateId& state = context_q.front();
    if (order_out) {
      (*order_out)[state] = state_number;
    }

    const Weight final_weight = context_fst.Final(state);
    if (final_weight != Weight::Zero()) {
      BitmapIndex::Set(final_bits, state_number);
      final_probs[final_bit] = final_weight;
      ++final_bit;
    }

    for (const auto& arc : GetArcs(context_fst, state)) {
      context_words[context_arc] = arc.ilabel;
      backoff[context_arc] = arc.weight;
      ++context_arc;
      BitmapIndex::Set(context_bits, context_bit++);
      context_q.push(arc.nextstate);
    }
    ++context_bit;

    for (ArcIterator<Fst<A>> aiter(fst, state); !aiter.Done(); aiter.Next()) {
      const Arc& arc = aiter.Value();
      if (arc.ilabel != 0) {
        future_words[future_arc] = arc.ilabel;
        future_probs[future_arc] = arc.weight;
        ++future_arc;
        BitmapIndex::Set(future_bits, future_bit++);
      }
    }
    ++future_bit;
    ++state_number;
    context_q.pop();
  }

  if ((state_number != num_states) || (context_bit != num_states * 2 + 1) ||
      (context_arc != num_states) || (future_arc != num_futures) ||
      (future_bit != num_futures + num_states + 1) ||
      (final_bit != num_final)) {
    FSTERROR() << "Structure problems detected during construction";
    SetProperties(kError, kError);
    return;
  }

  Init(data, std::move(data_region));
}

template <typename A>
inline void NGramFstImpl<A>::Init(absl::Span<const char> data,
                                  std::unique_ptr<MappedFile> data_region) {
  ResetData();
  data_region_ = std::move(data_region);
  data_ = data;
  constexpr size_t kHeaderSize =
      sizeof(num_states_) + sizeof(num_futures_) + sizeof(num_final_);
  if (data_.size() < kHeaderSize) {
    FSTERROR() << "Malformed file";
    SetProperties(kError, kError);
    ResetData();
    return;
  }
  size_t offset = 0;
  std::memcpy(&num_states_, data_.data() + offset, sizeof(num_states_));
  offset += sizeof(num_states_);
  std::memcpy(&num_futures_, data_.data() + offset, sizeof(num_futures_));
  offset += sizeof(num_futures_);
  std::memcpy(&num_final_, data_.data() + offset, sizeof(num_final_));
  offset += sizeof(num_final_);
  const size_t storage_size = Storage(num_states_, num_futures_, num_final_);
  const uint64_t context_bits = num_states_ * 2 + 1;
  const uint64_t future_bits = num_futures_ + num_states_ + 1;
  const uintptr_t addr = reinterpret_cast<uintptr_t>(data_.data());
  if (num_final_ > num_states_ || storage_size == 0 ||
      num_states_ >
          static_cast<uint64_t>(std::numeric_limits<StateId>::max()) ||
      data_.size() < storage_size || context_bits >= (uint64_t{1} << 32) ||
      future_bits >= (uint64_t{1} << 32) || addr % alignof(uint64_t) != 0 ||
      addr % alignof(Label) != 0 || addr % alignof(Weight) != 0) {
    FSTERROR() << "Malformed file";
    SetProperties(kError, kError);
    ResetData();
    return;
  }
  data_ = data_.first(storage_size);
  const size_t context_bitmap_words = BitmapIndex::StorageSize(context_bits);
  const absl::Span<const uint64_t> context_span(
      reinterpret_cast<const uint64_t*>(data_.data() + offset),
      context_bitmap_words);
  offset += context_bitmap_words * sizeof(uint64_t);
  const size_t future_bitmap_words = BitmapIndex::StorageSize(future_bits);
  const absl::Span<const uint64_t> future_span(
      reinterpret_cast<const uint64_t*>(data_.data() + offset),
      future_bitmap_words);
  offset += future_bitmap_words * sizeof(uint64_t);
  const size_t final_bitmap_words = BitmapIndex::StorageSize(num_states_);
  const absl::Span<const uint64_t> final_span(
      reinterpret_cast<const uint64_t*>(data_.data() + offset),
      final_bitmap_words);
  offset += final_bitmap_words * sizeof(uint64_t);
  context_words_ = absl::MakeConstSpan(
      reinterpret_cast<const Label*>(data_.data() + offset), num_states_);
  offset += (num_states_ + 1) * sizeof(Label);
  future_words_ = absl::MakeConstSpan(
      reinterpret_cast<const Label*>(data_.data() + offset), num_futures_);
  offset += num_futures_ * sizeof(Label);
  offset = (offset + sizeof(Weight) - 1) & ~(sizeof(Weight) - 1);
  backoff_ = absl::MakeConstSpan(
      reinterpret_cast<const Weight*>(data_.data() + offset), num_states_);
  offset += (num_states_ + 1) * sizeof(Weight);
  final_probs_ = absl::MakeConstSpan(
      reinterpret_cast<const Weight*>(data_.data() + offset), num_final_);
  offset += num_final_ * sizeof(Weight);
  future_probs_ = absl::MakeConstSpan(
      reinterpret_cast<const Weight*>(data_.data() + offset), num_futures_);

  auto has_nonzero_padding = [](absl::Span<const uint64_t> span,
                                size_t num_bits) {
    const size_t rem = num_bits % BitmapIndex::kStorageBitSize;
    return rem != 0 && !span.empty() && (span.back() >> rem) != 0;
  };
  if (has_nonzero_padding(context_span, context_bits) ||
      has_nonzero_padding(future_span, future_bits) ||
      has_nonzero_padding(final_span, num_states_)) {
    FSTERROR() << "Malformed file";
    SetProperties(kError, kError);
    ResetData();
    return;
  }

  context_index_.BuildIndex(context_span, context_bits,
                            /*enable_select_0_index=*/true,
                            /*enable_select_1_index=*/true);
  future_index_.BuildIndex(future_span, future_bits,
                           /*enable_select_0_index=*/true,
                           /*enable_select_1_index=*/false);
  final_index_.BuildIndex(final_span, num_states_);

  // Validate O(1) bitmap invariants. Checking the full LOUDS prefix invariant
  // (`s < Select1(s) <= 2 * s` for every state `s`) would add an O(N)
  // per-state `Select1` pass on load; callers must supply valid LOUDS data,
  // and runtime queries assert structural invariants via
  // `ABSL_HARDENING_ASSERT`.
  select_root_ = context_index_.Select0s(0);
  const size_t root_offset = context_index_.Rank1(2);
  if (context_index_.GetOnesCount() != num_states_ ||
      context_index_.Get(context_bits - 1) ||
      future_index_.GetOnesCount() != num_futures_ || future_index_.Get(0) ||
      future_index_.Get(future_bits - 1) ||
      final_index_.GetOnesCount() > num_final_ || select_root_.first != 1 ||
      select_root_.second < 2 || !context_index_.Get(2) ||
      root_offset > context_words_.size() ||
      select_root_.second - 2 > context_words_.size() - root_offset) {
    FSTERROR() << "Malformed file";
    SetProperties(kError, kError);
    ResetData();
    return;
  }
  root_children_ = context_words_.subspan(root_offset, select_root_.second - 2);
  start_ = 1;
}

template <typename A>
inline void NGramFstImpl<A>::Init(const char* data,
                                  std::unique_ptr<MappedFile> data_region) {
  if (data == nullptr) {
    FSTERROR() << "Malformed file";
    SetProperties(kError, kError);
    ResetData();
    return;
  }
  if (data_region != nullptr && data_region->size() > 0 &&
      data == data_region->data()) {
    const absl::Span<const char> data_span = data_region->AsSpan<char>();
    Init(data_span, std::move(data_region));
    return;
  }
  uint64_t num_states = 0;
  uint64_t num_futures = 0;
  uint64_t num_final = 0;
  std::memcpy(&num_states, data, sizeof(num_states));
  std::memcpy(&num_futures, data + sizeof(num_states), sizeof(num_futures));
  std::memcpy(&num_final, data + sizeof(num_states) + sizeof(num_futures),
              sizeof(num_final));
  const size_t storage_size = Storage(num_states, num_futures, num_final);
  if (storage_size == 0) {
    FSTERROR() << "Malformed file";
    SetProperties(kError, kError);
    ResetData();
    return;
  }
  Init(absl::MakeConstSpan(data, storage_size), std::move(data_region));
}

template <typename A>
inline typename A::StateId NGramFstImpl<A>::Transition(
    const std::vector<Label>& context, Label future) const {
  // In the LOUDS context trie, the children of the node with rank r occupy
  // the run of ones strictly between zeros = Select0s(r). Every position p in
  // (zeros.first, zeros.second] is preceded by exactly r + 1 zeros, so
  // Rank1(p) == p - r - 1, and the node has children iff
  // zeros.second > zeros.first + 1.
  absl::Span<const Label> children = root_children_;
  auto loc = std::lower_bound(children.begin(), children.end(), future);
  if (loc == children.end() || *loc != future) {
    // State 0 is the root (unigram backoff) state, i.e., Rank1(0) == 0.
    return 0;
  }
  size_t node = 2 + (loc - children.begin());
  // The root has rank 0.
  size_t node_rank = node - 1;
  std::pair<size_t, size_t> zeros = context_index_.Select0s(node_rank);
  size_t first_child = zeros.first + 1;
  if (first_child >= zeros.second || first_child <= node_rank ||
      first_child - node_rank - 1 > context_words_.size()) {
    return node_rank;
  }
  for (int word = context.size() - 1; word >= 0; --word) {
    const size_t num_node_children = zeros.second - first_child;
    const size_t child_offset = first_child - node_rank - 1;
    ABSL_HARDENING_ASSERT(num_node_children <=
                          context_words_.size() - child_offset);
    children = context_words_.subspan(child_offset, num_node_children);
    loc = std::lower_bound(children.begin(), children.end(), context[word]);
    if (loc == children.end() || *loc != context[word]) {
      break;
    }
    node = first_child + (loc - children.begin());
    node_rank = node - node_rank - 1;
    zeros = context_index_.Select0s(node_rank);
    first_child = zeros.first + 1;
    if (first_child >= zeros.second || first_child <= node_rank ||
        first_child - node_rank - 1 > context_words_.size()) {
      break;
    }
  }
  return node_rank;
}

}  // namespace internal

/*****************************************************************************/
template <class A>
class NGramFstMatcher : public MatcherBase<A> {
 public:
  typedef A Arc;
  typedef typename A::Label Label;
  typedef typename A::StateId StateId;
  typedef typename A::Weight Weight;

  // This makes a copy of the FST.
  NGramFstMatcher(const NGramFst<A>& fst, MatchType match_type)
      : owned_fst_(fst.Copy()),
        fst_(*owned_fst_),
        inst_(fst_.inst_),
        match_type_(match_type),
        current_loop_(false),
        loop_(kNoLabel, 0, A::Weight::One(), kNoStateId) {
    if (match_type_ == MATCH_OUTPUT) {
      std::swap(loop_.ilabel, loop_.olabel);
    }
  }

  // This doesn't copy the FST.
  NGramFstMatcher(const NGramFst<A>* fst, MatchType match_type)
      : fst_(*fst),
        inst_(fst_.inst_),
        match_type_(match_type),
        current_loop_(false),
        loop_(kNoLabel, 0, A::Weight::One(), kNoStateId) {
    if (match_type_ == MATCH_OUTPUT) {
      std::swap(loop_.ilabel, loop_.olabel);
    }
  }

  // This makes a copy of the FST.
  NGramFstMatcher(const NGramFstMatcher<A>& matcher, bool safe = false)
      : owned_fst_(matcher.fst_.Copy(safe)),
        fst_(*owned_fst_),
        inst_(matcher.inst_),
        match_type_(matcher.match_type_),
        current_loop_(false),
        loop_(kNoLabel, 0, A::Weight::One(), kNoStateId) {
    if (match_type_ == MATCH_OUTPUT) {
      std::swap(loop_.ilabel, loop_.olabel);
    }
  }

  NGramFstMatcher<A>* Copy(bool safe = false) const override {
    return new NGramFstMatcher<A>(*this, safe);
  }

  MatchType Type(bool test) const override { return match_type_; }

  const Fst<A>& GetFst() const override { return fst_; }

  uint64_t Properties(uint64_t props) const override { return props; }

  void SetState(StateId s) final {
    fst_.GetImpl()->SetInstFuture(s, &inst_);
    current_loop_ = false;
  }

  bool Find(Label label) final {
    ABSL_HARDENING_ASSERT(inst_.state_ >= 0);
    const Label nolabel = kNoLabel;
    done_ = true;
    if (label == 0 || label == nolabel) {
      if (label == 0) {
        current_loop_ = true;
        loop_.nextstate = inst_.state_;
      }
      // The unigram state has no epsilon arc.
      if (inst_.state_ != 0) {
        arc_.ilabel = arc_.olabel = 0;
        fst_.GetImpl()->SetInstNode(&inst_);
        // The backoff state is the parent of this node in the context trie.
        arc_.nextstate = fst_.GetImpl()->BackoffState(inst_);
        arc_.weight = fst_.GetImpl()->backoff_[inst_.state_];
        done_ = false;
      }
    } else {
      current_loop_ = false;
      const absl::Span<const Label> futures =
          fst_.GetImpl()->future_words_.subspan(inst_.offset_,
                                                inst_.num_futures_);
      const auto search =
          std::lower_bound(futures.begin(), futures.end(), label);
      if (search != futures.end() && *search == label) {
        const size_t state = search - futures.begin();
        arc_.ilabel = arc_.olabel = label;
        arc_.weight = fst_.GetImpl()->future_probs_[inst_.offset_ + state];
        fst_.GetImpl()->SetInstContext(&inst_);
        arc_.nextstate = fst_.GetImpl()->Transition(inst_.context_, label);
        done_ = false;
      }
    }
    return !Done();
  }

  bool Done() const final { return !current_loop_ && done_; }

  const Arc& Value() const final { return (current_loop_) ? loop_ : arc_; }

  void Next() final {
    if (current_loop_) {
      current_loop_ = false;
    } else {
      done_ = true;
    }
  }

  ssize_t Priority(StateId s) final { return fst_.NumArcs(s); }

 private:
  std::unique_ptr<NGramFst<A>> owned_fst_;
  const NGramFst<A>& fst_;
  NGramFstInst<A> inst_;
  MatchType match_type_;  // Supplied by caller
  bool done_;
  Arc arc_;
  bool current_loop_;  // Current arc is the implicit loop
  Arc loop_;
};

/*****************************************************************************/
// Specialization for NGramFst; see generic version in fst.h
// for sample usage. This version should inline.
template <class A>
class StateIterator<NGramFst<A>> : public StateIteratorBase<A> {
 public:
  typedef typename A::StateId StateId;

  explicit StateIterator(const NGramFst<A>& fst)
      : s_(0), num_states_(fst.NumStates()) {}

  bool Done() const final { return s_ >= num_states_; }

  StateId Value() const final {
    ABSL_HARDENING_ASSERT(!Done());
    return s_;
  }

  void Next() final { ++s_; }

  void Reset() final { s_ = 0; }

 private:
  StateId s_;
  StateId num_states_;
};

/*****************************************************************************/
template <class A>
class ArcIterator<NGramFst<A>> : public ArcIteratorBase<A> {
 public:
  typedef A Arc;
  typedef typename A::Label Label;
  typedef typename A::StateId StateId;
  typedef typename A::Weight Weight;

  ArcIterator(const NGramFst<A>& fst, StateId state)
      : lazy_(~0), impl_(fst.GetImpl()), i_(0), flags_(kArcValueFlags) {
    inst_ = fst.inst_;
    impl_->SetInstFuture(state, &inst_);
    impl_->SetInstNode(&inst_);
  }

  bool Done() const final {
    return i_ >=
           ((inst_.node_ == 0) ? inst_.num_futures_ : inst_.num_futures_ + 1);
  }

  const Arc& Value() const final {
    ABSL_HARDENING_ASSERT(!Done());
    bool eps = (inst_.node_ != 0 && i_ == 0);
    const size_t idx = (inst_.node_ == 0) ? i_ : i_ - 1;
    if (flags_ & lazy_ & (kArcILabelValue | kArcOLabelValue)) {
      arc_.ilabel = arc_.olabel =
          eps ? 0 : impl_->future_words_[inst_.offset_ + idx];
      lazy_ &= ~(kArcILabelValue | kArcOLabelValue);
    }
    if (flags_ & lazy_ & kArcNextStateValue) {
      if (eps) {
        arc_.nextstate = impl_->BackoffState(inst_);
      } else {
        if (lazy_ & kArcNextStateValue) {
          impl_->SetInstContext(&inst_);  // first time only.
        }
        arc_.nextstate = impl_->Transition(
            inst_.context_, impl_->future_words_[inst_.offset_ + idx]);
      }
      lazy_ &= ~kArcNextStateValue;
    }
    if (flags_ & lazy_ & kArcWeightValue) {
      arc_.weight = eps ? impl_->backoff_[inst_.state_]
                        : impl_->future_probs_[inst_.offset_ + idx];
      lazy_ &= ~kArcWeightValue;
    }
    return arc_;
  }

  void Next() final {
    ++i_;
    lazy_ = ~0;
  }

  size_t Position() const final { return i_; }

  void Reset() final {
    i_ = 0;
    lazy_ = ~0;
  }

  void Seek(size_t a) final {
    if (i_ != a) {
      i_ = a;
      lazy_ = ~0;
    }
  }

  uint8_t Flags() const final { return flags_; }

  void SetFlags(uint8_t flags, uint8_t mask) final {
    flags_ &= ~mask;
    flags_ |= (flags & kArcValueFlags);
  }

 private:
  mutable Arc arc_;
  mutable uint8_t lazy_;
  const internal::NGramFstImpl<A>* impl_;  // Borrowed reference.
  mutable NGramFstInst<A> inst_;

  size_t i_;
  uint8_t flags_;
};

}  // namespace fst
#endif  // OPENFST_EXTENSIONS_NGRAM_NGRAM_FST_H_
