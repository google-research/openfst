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
// Simple concrete immutable FST whose states and arcs are each stored in
// single arrays.

#ifndef OPENFST_LIB_CONST_FST_H_
#define OPENFST_LIB_CONST_FST_H_

#include <algorithm>
#include <climits>
#include <cstddef>
#include <cstdint>
#include <ios>
#include <istream>
#include <limits>
#include <memory>
#include <ostream>
#include <string>

#include "absl/base/attributes.h"
#include "absl/base/dynamic_annotations.h"
#include "absl/base/macros.h"
#include "absl/log/log.h"
#include "absl/strings/string_view.h"
#include "absl/types/span.h"
#include "openfst/lib/arc.h"
#include "openfst/lib/expanded-fst.h"
#include "openfst/lib/fst-decl.h"
#include "openfst/lib/fst.h"
#include "openfst/lib/mapped-file.h"
#include "openfst/lib/properties.h"
#include "openfst/lib/test-properties.h"
#include "openfst/lib/util.h"

namespace fst {

template <class A, class Unsigned>
class ConstFst;

template <class F, class G>
void Cast(const F&, G*);

namespace internal {

// States and arcs each implemented by single arrays, templated on the
// Arc definition. Unsigned is used to represent indices into the arc array.
template <class A, class Unsigned>
class ConstFstImpl : public FstImpl<A> {
 public:
  using Arc = A;
  using StateId = typename Arc::StateId;
  using Weight = typename Arc::Weight;

  using FstImpl<A>::SetInputSymbols;
  using FstImpl<A>::SetOutputSymbols;
  using FstImpl<A>::SetType;
  using FstImpl<A>::SetProperties;
  using FstImpl<A>::Properties;

  ConstFstImpl() {
    std::string type = "const";
    if constexpr (sizeof(Unsigned) != sizeof(uint32_t)) {
      type += std::to_string(CHAR_BIT * sizeof(Unsigned));
    }
    SetType(type);
    SetProperties(kNullProperties | kStaticProperties);
  }

  explicit ConstFstImpl(const Fst<Arc>& fst);

  StateId Start() const { return start_; }

  Weight Final(StateId s) const { return GetState(s).final_weight; }

  StateId NumStates() const { return static_cast<StateId>(states_.size()); }

  size_t NumArcs(StateId s) const { return GetState(s).narcs; }

  size_t NumInputEpsilons(StateId s) const { return GetState(s).niepsilons; }

  size_t NumOutputEpsilons(StateId s) const { return GetState(s).noepsilons; }

  static ConstFstImpl* Read(std::istream& strm, const FstReadOptions& opts);

  absl::Span<const Arc> Arcs(StateId s) const ABSL_ATTRIBUTE_LIFETIME_BOUND {
    const ConstState& state = GetState(s);
    return arcs_.subspan(state.pos, state.narcs);
  }

  // Provide information needed for generic state iterator.
  void InitStateIterator(StateIteratorData<Arc>* data) const {
    data->base = nullptr;
    data->nstates = NumStates();
  }

  // Provide information needed for the generic arc iterator.
  void InitArcIterator(StateId s, ArcIteratorData<Arc>* data) const {
    const absl::Span<const Arc> arcs = Arcs(s);
    data->base = nullptr;
    data->arcs = arcs.data();
    data->narcs = arcs.size();
    data->ref_count = nullptr;
  }

  // Maximum number of arcs.
  static constexpr uint64_t kMaxArcs = MaxFstCount<Unsigned>();
  // Maximum number of states during read.
  static constexpr uint64_t kMaxStates = MaxFstCount<StateId>();

 private:
  // Used to find narcs_ and nstates_ in Write.
  friend class ConstFst<Arc, Unsigned>;

  // States implemented by array *states_ below, arcs by (single) *arcs_.
  struct ConstState {
    Weight final_weight;  // Final weight.
    Unsigned pos;         // Start of state's arcs in *arcs_.
    Unsigned narcs;       // Number of arcs (per state).
    Unsigned niepsilons;  // Number of input epsilons.
    Unsigned noepsilons;  // Number of output epsilons.

    ConstState() : final_weight(Weight::Zero()) {}
  };

  const ConstState& GetState(StateId s) const {
    // `states_.size()` is bounded by `kMaxStates <= SIZE_MAX / 2`. When
    // `sizeof(StateId) <= sizeof(size_t)`, negative `s` sign-extends to
    // `>= SIZE_MAX / 2 + 1`, so `states_[...]` traps both negative and
    // out-of-range state IDs in a single unsigned bounds check.
    if constexpr (sizeof(StateId) > sizeof(size_t)) {
      ABSL_HARDENING_ASSERT(s >= 0 &&
                            static_cast<uint64_t>(s) < states_.size());
    }
    return states_[static_cast<size_t>(s)];
  }

  // Properties always true of this FST class.
  static constexpr uint64_t kStaticProperties = kExpanded;
  // Current unaligned file format version. The unaligned version was added and
  // made the default since the aligned version does not work on pipes.
  static constexpr int kFileVersion = 2;
  // Current aligned file format version.
  static constexpr int kAlignedFileVersion = 1;
  // Minimum file format version supported.
  static constexpr int kMinFileVersion = 1;

  std::unique_ptr<MappedFile> states_region_;  // Mapped file for states.
  std::unique_ptr<MappedFile> arcs_region_;    // Mapped file for arcs.
  absl::Span<const ConstState> states_;        // States representation.
  absl::Span<const Arc> arcs_;                 // Arcs representation.
  StateId start_ = kNoStateId;                 // Initial state.

  ConstFstImpl(const ConstFstImpl&) = delete;
  ConstFstImpl& operator=(const ConstFstImpl&) = delete;
};

template <class Arc, class Unsigned>
ConstFstImpl<Arc, Unsigned>::ConstFstImpl(const Fst<Arc>& fst) {
  std::string type = "const";
  if constexpr (sizeof(Unsigned) != sizeof(uint32_t)) {
    type += std::to_string(CHAR_BIT * sizeof(Unsigned));
  }
  SetType(type);
  SetInputSymbols(fst.InputSymbols());
  SetOutputSymbols(fst.OutputSymbols());
  start_ = fst.Start();
  // Counts states and arcs.
  constexpr uint64_t kMaxAllocArcs = std::min<uint64_t>(
      kMaxArcs, std::numeric_limits<size_t>::max() / sizeof(Arc));
  uint64_t nstates = 0;
  uint64_t narcs = 0;
  for (StateIterator<Fst<Arc>> siter(fst); !siter.Done(); siter.Next()) {
    ++nstates;
    const size_t state_narcs = fst.NumArcs(siter.Value());
    if (state_narcs > kMaxAllocArcs - narcs) {
      FSTERROR() << "ConstFst: Number of arcs exceeds maximum " << kMaxArcs
                 << " for index type";
      SetProperties(kError, kError);
      start_ = kNoStateId;
      return;
    }
    narcs += state_narcs;
  }
  if (nstates > kMaxStates ||
      nstates > std::numeric_limits<size_t>::max() / sizeof(ConstState)) {
    FSTERROR() << "ConstFst: Number of states " << nstates
               << " exceeds maximum " << kMaxStates << " for state ID type";
    SetProperties(kError, kError);
    start_ = kNoStateId;
    return;
  }
  states_region_.reset(MappedFile::AllocateType<ConstState>(nstates));
  arcs_region_.reset(MappedFile::AllocateType<Arc>(narcs));
  absl::Span<ConstState> states = states_region_->AsMutableSpan<ConstState>();
  absl::Span<Arc> arcs = arcs_region_->AsMutableSpan<Arc>();
  size_t pos = 0;
  for (StateId s = 0; s < static_cast<StateId>(nstates); ++s) {
    ConstState& state = states[s];
    state.final_weight = fst.Final(s);
    state.pos = pos;
    state.narcs = 0;
    state.niepsilons = 0;
    state.noepsilons = 0;
    for (ArcIterator<Fst<Arc>> aiter(fst, s); !aiter.Done(); aiter.Next()) {
      const auto& arc = aiter.Value();
      ++state.narcs;
      if (arc.ilabel == 0) ++state.niepsilons;
      if (arc.olabel == 0) ++state.noepsilons;
      arcs[pos] = arc;
      ++pos;
    }
  }
  states_ = states;
  arcs_ = arcs;
  const auto props =
      fst.Properties(kMutable, false)
          ? fst.Properties(kCopyProperties, true)
          : CheckProperties(
                fst, kCopyProperties & ~kWeightedCycles & ~kUnweightedCycles,
                kCopyProperties);
  SetProperties(props | kStaticProperties);
}

template <class Arc, class Unsigned>
ConstFstImpl<Arc, Unsigned>* ConstFstImpl<Arc, Unsigned>::Read(
    std::istream& strm, const FstReadOptions& opts) {
  auto impl = std::make_unique<ConstFstImpl>();
  FstHeader hdr;
  if (!impl->ReadHeader(strm, opts, kMinFileVersion, &hdr)) return nullptr;
  if (hdr.NumStates() < 0 || hdr.NumStates() > kMaxStates) {
    LOG(ERROR) << "ConstFst::Read: Invalid number of states: "
               << hdr.NumStates() << " > " << kMaxStates << " for "
               << opts.source;
    return nullptr;
  }
  const StateId nstates = hdr.NumStates();
  if (static_cast<uint64_t>(nstates) >
      std::numeric_limits<size_t>::max() / sizeof(ConstState)) {
    LOG(ERROR) << "ConstFst::Read: States byte size overflow for "
               << opts.source;
    return nullptr;
  }
  if (hdr.Start() != kNoStateId &&
      (hdr.Start() < 0 || hdr.Start() >= nstates)) {
    LOG(ERROR) << "ConstFst::Read: Invalid start state " << hdr.Start()
               << " for FST with " << nstates << " states: " << opts.source;
    return nullptr;
  }
  impl->start_ = hdr.Start();
  if (hdr.NumArcs() < 0 || hdr.NumArcs() > kMaxArcs) {
    LOG(ERROR) << "ConstFst::Read: Invalid number of arcs: " << hdr.NumArcs()
               << " > " << kMaxArcs << " for " << opts.source;
    return nullptr;
  }
  const uint64_t narcs = hdr.NumArcs();
  if (narcs > std::numeric_limits<size_t>::max() / sizeof(Arc)) {
    LOG(ERROR) << "ConstFst::Read: Arcs byte size overflow for " << opts.source;
    return nullptr;
  }
  // Ensures compatibility.
  if (hdr.Version() == kAlignedFileVersion) {
    hdr.SetFlags(hdr.GetFlags() | FstHeader::IS_ALIGNED);
  }
  if ((hdr.GetFlags() & FstHeader::IS_ALIGNED) && !AlignInput(strm)) {
    LOG(ERROR) << "ConstFst::Read: Alignment failed: " << opts.source;
    return nullptr;
  }
  impl->states_region_.reset(MappedFile::MapType<ConstState>(
      strm, opts.mode == FstReadOptions::MAP, opts.source,
      static_cast<size_t>(nstates)));
  if (!strm || !impl->states_region_) {
    LOG(ERROR) << "ConstFst::Read: Read failed: " << opts.source;
    return nullptr;
  }
  impl->states_ = impl->states_region_->template AsSpan<ConstState>();
  if ((hdr.GetFlags() & FstHeader::IS_ALIGNED) && !AlignInput(strm)) {
    LOG(ERROR) << "ConstFst::Read: Alignment failed: " << opts.source;
    return nullptr;
  }
  impl->arcs_region_.reset(
      MappedFile::MapType<Arc>(strm, opts.mode == FstReadOptions::MAP,
                               opts.source, static_cast<size_t>(narcs)));
  if (!strm || !impl->arcs_region_) {
    LOG(ERROR) << "ConstFst::Read: Read failed: " << opts.source;
    return nullptr;
  }
  impl->arcs_ = impl->arcs_region_->template AsSpan<Arc>();

  // Check states.
  for (StateId s = 0; s < nstates; ++s) {
    const ConstState& state = impl->states_[s];
    if (state.pos > impl->arcs_.size() ||
        state.narcs > impl->arcs_.size() - state.pos) {
      LOG(ERROR) << "ConstFst::Read: state " << s
                 << " arc range out of bounds: " << opts.source;
      return nullptr;
    }
  }
  if (opts.verify) {
    StateId max_next_state = std::numeric_limits<StateId>::min();
    StateId min_next_state = std::numeric_limits<StateId>::max();
    for (const Arc& arc : impl->arcs_) {
      const StateId nextstate = arc.nextstate;
      if (nextstate == kNoStateId) {
        LOG(ERROR) << "ConstFst::Read: Disallowed next state: " << kNoStateId;
        return nullptr;
      }
      max_next_state = std::max(nextstate, max_next_state);
      min_next_state = std::min(nextstate, min_next_state);
    }
    if (!impl->arcs_.empty()) {
      if (min_next_state < 0) {
        LOG(ERROR) << "ConstFst::Read: Next state is negative: "
                   << min_next_state;
        return nullptr;
      }
      if (max_next_state >= nstates) {
        LOG(ERROR) << "ConstFst::Read: Next state " << max_next_state
                   << " is larger than total number of states " << nstates;
        return nullptr;
      }
    }
  }

  return impl.release();
}

}  // namespace internal

// Simple concrete immutable FST. This class attaches interface to
// implementation and handles reference counting, delegating most methods to
// ImplToExpandedFst. The unsigned type U is used to represent indices into the
// arc array (default declared in fst-decl.h).
//
// ConstFst is thread-safe.
template <class A, class Unsigned>
class ConstFst : public ImplToExpandedFst<internal::ConstFstImpl<A, Unsigned>> {
  using Base = ImplToExpandedFst<internal::ConstFstImpl<A, Unsigned>>;

 public:
  using Arc = A;
  using StateId = typename Arc::StateId;

  using typename Base::Impl;
  using ConstState = typename Impl::ConstState;

  friend class StateIterator<ConstFst<Arc, Unsigned>>;
  friend class ArcIterator<ConstFst<Arc, Unsigned>>;

  template <class F, class G>
  void friend Cast(const F&, G*);

  ConstFst() : Base(std::make_shared<Impl>()) {}

  explicit ConstFst(const Fst<Arc>& fst) : Base(std::make_shared<Impl>(fst)) {}

  ConstFst(const ConstFst& fst, bool unused_safe = false)
      : Base(fst.GetSharedImpl()) {}

  // Gets a copy of this ConstFst. See Fst<>::Copy() for further doc.
  ConstFst* Copy(bool safe = false) const override {
    return new ConstFst(*this, safe);
  }

  // Reads a ConstFst from an input stream, returning nullptr on error.
  static ConstFst* Read(std::istream& strm, const FstReadOptions& opts) {
    auto* impl = Impl::Read(strm, opts);
    return impl ? new ConstFst(std::shared_ptr<Impl>(impl)) : nullptr;
  }

  // Read a ConstFst from a file; return nullptr on error; empty source reads
  // from standard input.
  static ConstFst* Read(absl::string_view source) {
    auto* impl = Base::Read(source);
    return impl ? new ConstFst(std::shared_ptr<Impl>(impl)) : nullptr;
  }

  bool Write(std::ostream& strm, const FstWriteOptions& opts) const override {
    return WriteFst(*this, strm, opts);
  }

  bool Write(const std::string& source) const override {
    return Fst<Arc>::WriteFile(source);
  }

  template <class FST>
  static bool WriteFst(const FST& fst, std::ostream& strm,
                       const FstWriteOptions& opts);

  void InitStateIterator(StateIteratorData<Arc>* data) const override {
    GetImpl()->InitStateIterator(data);
  }

  void InitArcIterator(StateId s, ArcIteratorData<Arc>* data) const override {
    GetImpl()->InitArcIterator(s, data);
  }

 private:
  explicit ConstFst(std::shared_ptr<Impl> impl) : Base(std::move(impl)) {}

  using Base::GetImpl;

  // Uses overloading to extract the type of the argument.
  static const Impl* GetImplIfConstFst(const ConstFst& const_fst) {
    return const_fst.GetImpl();
  }

  // NB: this does not give privileged treatment to subtypes of ConstFst.
  template <typename FST>
  static Impl* GetImplIfConstFst(const FST& fst) {
    return nullptr;
  }

  ConstFst& operator=(const ConstFst&) = delete;
};

// Writes FST in Const format, potentially with a pass over the machine before
// writing to compute number of states and arcs.
template <class Arc, class Unsigned>
template <class FST>
bool ConstFst<Arc, Unsigned>::WriteFst(const FST& fst, std::ostream& strm,
                                       const FstWriteOptions& opts) {
  const auto file_version =
      opts.align ? internal::ConstFstImpl<Arc, Unsigned>::kAlignedFileVersion
                 : internal::ConstFstImpl<Arc, Unsigned>::kFileVersion;
  size_t num_arcs = 0;    // To silence -Wsometimes-uninitialized warnings.
  size_t num_states = 0;  // Ditto.
  std::streamoff start_offset = 0;
  bool update_header = true;
  if (const auto* impl = GetImplIfConstFst(fst)) {
    num_arcs = impl->arcs_.size();
    num_states = impl->states_.size();
    update_header = false;
  } else if (opts.stream_write || (start_offset = strm.tellp()) == -1) {
    // precompute values needed for header when we cannot seek to rewrite it.
    num_arcs = 0;
    num_states = 0;
    for (StateIterator<FST> siter(fst); !siter.Done(); siter.Next()) {
      num_arcs += fst.NumArcs(siter.Value());
      ++num_states;
    }
    update_header = false;
  }
  FstHeader hdr;
  hdr.SetStart(fst.Start());
  hdr.SetNumStates(num_states);
  hdr.SetNumArcs(num_arcs);
  std::string type = "const";
  if constexpr (sizeof(Unsigned) != sizeof(uint32_t)) {
    type += std::to_string(CHAR_BIT * sizeof(Unsigned));
  }
  const auto properties =
      fst.Properties(kCopyProperties, true) |
      internal::ConstFstImpl<Arc, Unsigned>::kStaticProperties;
  internal::FstImpl<Arc>::WriteFstHeader(fst, strm, opts, file_version, type,
                                         properties, &hdr);
  if (opts.align && !AlignOutput(strm)) {
    LOG(ERROR) << "Could not align file during write after header";
    return false;
  }
  size_t pos = 0;
  size_t states = 0;
  ConstState state;
  for (StateIterator<FST> siter(fst); !siter.Done(); siter.Next()) {
    const auto s = siter.Value();
    state.final_weight = fst.Final(s);
    state.pos = pos;
    state.narcs = fst.NumArcs(s);
    state.niepsilons = fst.NumInputEpsilons(s);
    state.noepsilons = fst.NumOutputEpsilons(s);
    strm.write(reinterpret_cast<const char*>(&state), sizeof(state));
    pos += state.narcs;
    ++states;
  }
  hdr.SetNumStates(states);
  hdr.SetNumArcs(pos);
  if (opts.align && !AlignOutput(strm)) {
    LOG(ERROR) << "Could not align file during write after writing states";
  }
  for (StateIterator<FST> siter(fst); !siter.Done(); siter.Next()) {
    for (ArcIterator<FST> aiter(fst, siter.Value()); !aiter.Done();
         aiter.Next()) {
      const auto& arc = aiter.Value();
      // Arc may contain padding which has unspecified contents. Tell memory
      // sanitizer (MSan) to not complain about it when writing it to a file.
      ABSL_ANNOTATE_MEMORY_IS_INITIALIZED(reinterpret_cast<const char*>(&arc),
                                          sizeof(arc));
      strm.write(reinterpret_cast<const char*>(&arc), sizeof(arc));
    }
  }
  strm.flush();
  if (!strm) {
    LOG(ERROR) << "ConstFst::WriteFst: Write failed: " << opts.source;
    return false;
  }
  if (update_header) {
    return internal::FstImpl<Arc>::UpdateFstHeader(
        fst, strm, opts, file_version, type, properties, &hdr, start_offset);
  } else {
    if (hdr.NumStates() != num_states) {
      LOG(ERROR) << "Inconsistent number of states observed during write";
      return false;
    }
    if (hdr.NumArcs() != num_arcs) {
      LOG(ERROR) << "Inconsistent number of arcs observed during write";
      return false;
    }
  }
  return true;
}

// Specialization for ConstFst; see generic version in fst.h for sample usage
// (but use the ConstFst type instead). This version should inline.
template <class Arc, class Unsigned>
class StateIterator<ConstFst<Arc, Unsigned>> {
 public:
  using StateId = typename Arc::StateId;

  explicit StateIterator(const ConstFst<Arc, Unsigned>& fst)
      : nstates_(fst.GetImpl()->NumStates()), s_(0) {}

  bool Done() const { return s_ >= nstates_; }

  StateId Value() const { return s_; }

  void Next() { ++s_; }

  void Reset() { s_ = 0; }

 private:
  const StateId nstates_;
  StateId s_;
};

// Specialization for ConstFst; see generic version in fst.h for sample usage
// (but use the ConstFst type instead). This version should inline.
template <class Arc, class Unsigned>
class ArcIterator<ConstFst<Arc, Unsigned>> {
 public:
  using StateId = typename Arc::StateId;

  ArcIterator(const ConstFst<Arc, Unsigned>& fst, StateId s)
      : arcs_(fst.GetImpl()->Arcs(s)), i_(0) {}

  bool Done() const { return i_ >= arcs_.size(); }

  const Arc& Value() const { return arcs_[i_]; }

  void Next() { ++i_; }

  size_t Position() const { return i_; }

  void Reset() { i_ = 0; }

  void Seek(size_t a) { i_ = a; }

  constexpr uint8_t Flags() const { return kArcValueFlags; }

  void SetFlags(uint8_t, uint8_t) {}

 private:
  absl::Span<const Arc> arcs_;
  size_t i_;
};

// A useful alias when using StdArc.
using StdConstFst = ConstFst<StdArc>;

}  // namespace fst

#endif  // OPENFST_LIB_CONST_FST_H_
