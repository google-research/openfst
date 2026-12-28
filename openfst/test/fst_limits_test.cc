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
// Unit test for FST limits (CompactFst, ConstFst, and VectorFst).

#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "gtest/gtest.h"
#include "absl/base/options.h"
#include "absl/flags/flag.h"
#include "absl/flags/reflection.h"
#include "absl/types/span.h"
#include "openfst/lib/arc.h"
#include "openfst/lib/compact-fst.h"
#include "openfst/lib/const-fst.h"
#include "openfst/lib/fst.h"
#include "openfst/lib/properties.h"
#include "openfst/lib/util.h"
#include "openfst/lib/vector-fst.h"

namespace fst {
namespace {

// CompactFst limits tests.

using StdStringStore = CompactArcStore<StdArc::Label, uint32_t>;
using StdStringStore64 = CompactArcStore<StdArc::Label, uint64_t>;
using StdStringStore8 = CompactArcStore<StdArc::Label, uint8_t>;

TEST(CompactLimitsTest, MaxStatesTest) {
  StringCompactor<StdArc> compactor;
  FstReadOptions opts;
  for (const int64_t nstates :
       {static_cast<int64_t>(StdStringStore::kMaxStates + 1),
        static_cast<int64_t>(std::numeric_limits<StdArc::StateId>::max()) + 1,
        (int64_t{1} << 32) + 1, int64_t{-1}}) {
    FstHeader hdr;
    hdr.SetNumStates(nstates);
    hdr.SetNumArcs(0);
    hdr.SetStart(0);

    std::istringstream iss;
    EXPECT_EQ(StdStringStore::Read(iss, opts, hdr, compactor), nullptr);
  }
}

TEST(CompactLimitsTest, MaxArcsTest) {
  StringCompactor<StdArc> compactor;
  FstReadOptions opts;
  for (const int64_t narcs :
       {static_cast<int64_t>(StdStringStore::kMaxArcs + 1), int64_t{-1}}) {
    FstHeader hdr;
    hdr.SetNumStates(10);
    hdr.SetNumArcs(narcs);
    hdr.SetStart(0);

    std::istringstream iss;
    EXPECT_EQ(StdStringStore::Read(iss, opts, hdr, compactor), nullptr);
  }
  {
    FstHeader hdr;
    hdr.SetNumStates(10);
    hdr.SetNumArcs(StdStringStore64::kMaxArcs + 1);
    hdr.SetStart(0);

    std::istringstream iss;
    EXPECT_EQ(StdStringStore64::Read(iss, opts, hdr, compactor), nullptr);
  }
}

TEST(CompactLimitsTest, StartStateOutOfRangeTest) {
  StringCompactor<StdArc> compactor;
  FstReadOptions opts;
  for (const int64_t start : {int64_t{10}, int64_t{-2}}) {
    FstHeader hdr;
    hdr.SetNumStates(10);
    hdr.SetNumArcs(0);
    hdr.SetStart(start);

    std::istringstream iss;
    EXPECT_EQ(StdStringStore::Read(iss, opts, hdr, compactor), nullptr);
  }
}

// Variable-size compactor tests: the number of compacts is read from the
// serialized state offsets and must be validated.

using VarCompactor = UnweightedCompactor<StdArc>;
using VarStore = CompactArcStore<VarCompactor::Element, uint64_t>;
using VarStore8 = CompactArcStore<VarCompactor::Element, uint8_t>;

// Serializes an FST with the given state offsets followed by `ncompacts`
// zero-initialized elements.
std::string SerializeVarStore(absl::Span<const uint64_t> offsets,
                              size_t ncompacts) {
  std::string data;
  for (uint64_t offset : offsets) {
    data.append(reinterpret_cast<const char*>(&offset), sizeof(offset));
  }
  data.append(ncompacts * sizeof(VarCompactor::Element), '\0');
  return data;
}

std::string SerializeVarStore(uint64_t offset0, uint64_t offset1,
                              size_t ncompacts) {
  return SerializeVarStore({offset0, offset1}, ncompacts);
}

std::unique_ptr<VarStore> ReadVarStore(const std::string& data, int64_t narcs,
                                       int64_t nstates = 1) {
  FstHeader hdr;
  hdr.SetNumStates(nstates);
  hdr.SetNumArcs(narcs);
  hdr.SetStart(0);
  std::istringstream iss(data);
  FstReadOptions opts;
  return std::unique_ptr<VarStore>(
      VarStore::Read(iss, opts, hdr, VarCompactor()));
}

TEST(CompactLimitsTest, VariableSizeWellFormedTest) {
  EXPECT_NE(ReadVarStore(SerializeVarStore(0, 1, 1), /*narcs=*/1), nullptr);
  EXPECT_NE(
      ReadVarStore(SerializeVarStore({0, 1, 2}, 2), /*narcs=*/2, /*nstates=*/2),
      nullptr);
}

TEST(CompactLimitsTest, VariableSizeMaxCompactsTest) {
  EXPECT_EQ(ReadVarStore(SerializeVarStore(0, VarStore::kMaxArcs + 1, 0),
                         /*narcs=*/0),
            nullptr);
  // Would wrap around `ncompacts * sizeof(Element)` without the bound check.
  EXPECT_EQ(ReadVarStore(SerializeVarStore(0, uint64_t{1} << 63, 0),
                         /*narcs=*/0),
            nullptr);
}

TEST(CompactLimitsTest, VariableSizeNonZeroFirstOffsetTest) {
  EXPECT_EQ(ReadVarStore(SerializeVarStore(1, 1, 1), /*narcs=*/0), nullptr);
}

TEST(CompactLimitsTest, VariableSizeFewerCompactsThanArcsTest) {
  EXPECT_EQ(ReadVarStore(SerializeVarStore(0, 1, 1), /*narcs=*/2), nullptr);
}

TEST(CompactLimitsTest, VariableSizeNonMonotonicOffsetsTest) {
  // states_[1] > states_[2] (2 > 1), which would underflow
  // States(2) - States(1) when computing the arc range for state 1.
  EXPECT_EQ(
      ReadVarStore(SerializeVarStore({0, 2, 1}, 1), /*narcs=*/1, /*nstates=*/2),
      nullptr);
  // Interior offset exceeds ncompacts (states_[1] = 5 > states_[2] = 2).
  EXPECT_EQ(
      ReadVarStore(SerializeVarStore({0, 5, 2}, 2), /*narcs=*/2, /*nstates=*/2),
      nullptr);
}

TEST(CompactLimitsTest, SmallUnsignedFixedSizeOverflowTest) {
  // For Unsigned = uint8_t, kMaxArcs is 255. A StringCompactor has Size() == 1,
  // so 256 states require 256 compacts (> kMaxArcs).
  VectorFst<StdArc> vfst;
  for (int i = 0; i < 256; ++i) vfst.AddState();
  vfst.SetStart(0);
  for (int i = 0; i < 255; ++i) {
    vfst.AddArc(i, StdArc(1, 1, StdArc::Weight::One(), i + 1));
  }
  vfst.SetFinal(255, StdArc::Weight::One());

  const absl::FlagSaver fs;
  absl::SetFlag(&FLAGS_fst_error_fatal, false);
  CompactStringFst<StdArc, uint8_t> cfst_from_fst(vfst);
  EXPECT_EQ(cfst_from_fst.Properties(kError, false), kError);

  std::vector<StdArc::Label> labels(StdStringStore8::kMaxArcs + 1, 1);
  auto cfst_from_iters =
      MakeCompactStringFst<StdArc, uint8_t>(labels.begin(), labels.end());
  EXPECT_EQ(cfst_from_iters.Properties(kError, false), kError);

  // Read with nstates = 256 (ncompacts = 256 > kMaxArcs = 255) must fail.
  FstHeader hdr;
  hdr.SetNumStates(StdStringStore8::kMaxArcs + 1);
  hdr.SetNumArcs(StdStringStore8::kMaxArcs);
  hdr.SetStart(0);
  std::string data((StdStringStore8::kMaxArcs + 1) * sizeof(StdArc::Label),
                   '\0');
  std::istringstream iss(data);
  FstReadOptions opts;
  StringCompactor<StdArc> compactor;
  EXPECT_EQ(StdStringStore8::Read(iss, opts, hdr, compactor), nullptr);
}

TEST(CompactLimitsTest, SmallUnsignedVariableSizeOverflowTest) {
  // For Unsigned = uint8_t, kMaxArcs is 255. With UnweightedAcceptorCompactor
  // (Size() == -1), 1 state with 255 arcs plus its final transition requires
  // 256 compacts, overflowing uint8_t state offset states_[1].
  VectorFst<StdArc> vfst;
  vfst.AddState();
  vfst.SetStart(0);
  vfst.SetFinal(0, StdArc::Weight::One());
  for (int i = 0; i < 255; ++i) {
    vfst.AddArc(0, StdArc(i + 1, i + 1, StdArc::Weight::One(), 0));
  }

  const absl::FlagSaver fs;
  absl::SetFlag(&FLAGS_fst_error_fatal, false);
  CompactAcceptorFst<StdArc, uint8_t> cfst_from_fst(vfst);
  EXPECT_EQ(cfst_from_fst.Properties(kError, false), kError);

  std::vector<VarCompactor::Element> elements(
      VarStore8::kMaxArcs + 1, {{kNoLabel, kNoLabel}, kNoStateId});
  VarStore8 store_from_iters(elements.begin(), elements.end(), VarCompactor());
  EXPECT_TRUE(store_from_iters.Error());
}

#if defined(GTEST_HAS_DEATH_TEST) &&                  \
    (!defined(NDEBUG) || ABSL_OPTION_HARDENED == 1 || \
     ABSL_OPTION_HARDENED == 2)
TEST(CompactLimitsDeathTest, OutOfBoundsStateAndArcAccess) {
  VectorFst<StdArc> vfst;
  vfst.AddState();
  vfst.AddState();
  vfst.SetStart(0);
  vfst.AddArc(0, StdArc(1, 1, StdArc::Weight::One(), 1));
  vfst.SetFinal(1, StdArc::Weight::One());

  // Variable out-degree CompactFst (also expand state 0 into the cache so
  // negative state checks cannot silently read cached slots).
  const CompactAcceptorFst<StdArc> var_fst(vfst);
  {
    ArcIteratorData<StdArc> data;
    var_fst.InitArcIterator(0, &data);
    if (data.ref_count != nullptr) --(*data.ref_count);
  }
  for (const StdArc::StateId bad_s : {kNoStateId, -100, var_fst.NumStates()}) {
    EXPECT_DEATH((void)var_fst.Final(bad_s), "");
    EXPECT_DEATH((void)var_fst.NumArcs(bad_s), "");
    EXPECT_DEATH((void)var_fst.NumInputEpsilons(bad_s), "");
    EXPECT_DEATH((void)var_fst.NumOutputEpsilons(bad_s), "");
    EXPECT_DEATH((void)ArcIterator<CompactAcceptorFst<StdArc>>(var_fst, bad_s),
                 "");
    EXPECT_DEATH(
        {
          ArcIteratorData<StdArc> data;
          var_fst.InitArcIterator(bad_s, &data);
        },
        "");
  }
  EXPECT_DEATH(
      {
        ArcIterator<CompactAcceptorFst<StdArc>> aiter(var_fst, 0);
        aiter.Next();
        (void)aiter.Value();
      },
      "");
  EXPECT_DEATH(
      {
        ArcIterator<CompactAcceptorFst<StdArc>> aiter(var_fst, 1);
        (void)aiter.Value();
      },
      "");

  // Fixed out-degree CompactFst (StringCompactor).
  const CompactStringFst<StdArc> str_fst(vfst);
  for (const StdArc::StateId bad_s : {kNoStateId, -100, str_fst.NumStates()}) {
    EXPECT_DEATH((void)str_fst.Final(bad_s), "");
    EXPECT_DEATH((void)str_fst.NumArcs(bad_s), "");
    EXPECT_DEATH((void)str_fst.NumInputEpsilons(bad_s), "");
    EXPECT_DEATH((void)str_fst.NumOutputEpsilons(bad_s), "");
    EXPECT_DEATH((void)ArcIterator<CompactStringFst<StdArc>>(str_fst, bad_s),
                 "");
    EXPECT_DEATH(
        {
          ArcIteratorData<StdArc> data;
          str_fst.InitArcIterator(bad_s, &data);
        },
        "");
  }
  EXPECT_DEATH(
      {
        ArcIterator<CompactStringFst<StdArc>> aiter(str_fst, 0);
        aiter.Seek(5);
        (void)aiter.Value();
      },
      "");
}
#endif

// ConstFst limits tests.

using StdConstFstImpl = internal::ConstFstImpl<StdArc, uint32_t>;
using StdConstFstImpl64 = internal::ConstFstImpl<StdArc, uint64_t>;
using StdConstFstImpl8 = internal::ConstFstImpl<StdArc, uint8_t>;

FstHeader MakeConstHeader(int64_t nstates, int64_t narcs, int64_t start) {
  FstHeader hdr;
  hdr.SetFstType("const");
  hdr.SetArcType(StdArc::Type());
  hdr.SetVersion(2);
  hdr.SetNumStates(nstates);
  hdr.SetNumArcs(narcs);
  hdr.SetStart(start);
  return hdr;
}

TEST(ConstLimitsTest, MaxStatesTest) {
  // Include 1 valid ConstState (20 bytes) in the stream so that a 64-bit count
  // like (1LL << 32) + 1 that truncates to 1 when narrowed to int32_t StateId
  // would succeed if not validated before narrowing.
  const std::string one_state_data(20, '\0');
  for (const int64_t nstates :
       {static_cast<int64_t>(StdConstFstImpl::kMaxStates + 1),
        (int64_t{1} << 32) + 1, (int64_t{1} << 54) + 1, int64_t{-1}}) {
    FstHeader hdr = MakeConstHeader(nstates, /*narcs=*/0, /*start=*/0);
    std::istringstream iss(one_state_data);
    FstReadOptions opts;
    opts.header = &hdr;

    EXPECT_EQ(StdConstFstImpl::Read(iss, opts), nullptr);
  }
}

TEST(ConstLimitsTest, MaxArcsTest) {
  for (const int64_t narcs :
       {static_cast<int64_t>(StdConstFstImpl::kMaxArcs + 1), int64_t{-1}}) {
    FstHeader hdr = MakeConstHeader(/*nstates=*/10, narcs, /*start=*/0);
    std::istringstream iss;
    FstReadOptions opts;
    opts.header = &hdr;

    EXPECT_EQ(StdConstFstImpl::Read(iss, opts), nullptr);
  }
  {
    FstHeader hdr = MakeConstHeader(
        /*nstates=*/10, /*narcs=*/StdConstFstImpl64::kMaxArcs + 1, /*start=*/0);
    std::istringstream iss;
    FstReadOptions opts;
    opts.header = &hdr;

    EXPECT_EQ(StdConstFstImpl64::Read(iss, opts), nullptr);
  }
}

TEST(ConstLimitsTest, SmallUnsignedOverflowTest) {
  // For Unsigned = uint8_t, kMaxArcs is 255. Constructing or reading a
  // ConstFst<StdArc, uint8_t> with 256 arcs must fail rather than wrapping
  // ConstState::pos / ConstState::narcs.
  VectorFst<StdArc> vfst;
  vfst.AddState();
  vfst.SetStart(0);
  vfst.SetFinal(0, StdArc::Weight::One());
  for (int i = 0; i < 256; ++i) {
    vfst.AddArc(0, StdArc(i + 1, i + 1, StdArc::Weight::One(), 0));
  }

  const absl::FlagSaver fs;
  absl::SetFlag(&FLAGS_fst_error_fatal, false);
  ConstFst<StdArc, uint8_t> cfst(vfst);
  EXPECT_EQ(cfst.Properties(kError, false), kError);

  FstHeader hdr;
  hdr.SetFstType("const8");
  hdr.SetArcType(StdArc::Type());
  hdr.SetVersion(2);
  hdr.SetNumStates(1);
  hdr.SetNumArcs(StdConstFstImpl8::kMaxArcs + 1);
  hdr.SetStart(0);

  std::istringstream iss;
  FstReadOptions opts;
  opts.header = &hdr;
  EXPECT_EQ(StdConstFstImpl8::Read(iss, opts), nullptr);
}

TEST(ConstLimitsTest, StartStateOutOfRangeTest) {
  // Include 1 valid ConstState (20 bytes) in the stream so that a 64-bit start
  // state like (1LL << 32) that truncates to 0 when narrowed to int32_t StateId
  // would succeed on a 1-state FST if not validated before narrowing.
  const std::string one_state_data(20, '\0');
  for (const int64_t start : {int64_t{1}, int64_t{-2}, int64_t{1} << 32}) {
    FstHeader hdr = MakeConstHeader(/*nstates=*/1, /*narcs=*/0, start);
    std::istringstream iss(one_state_data);
    FstReadOptions opts;
    opts.header = &hdr;

    EXPECT_EQ(StdConstFstImpl::Read(iss, opts), nullptr);
  }
}

#if defined(GTEST_HAS_DEATH_TEST) &&                  \
    (!defined(NDEBUG) || ABSL_OPTION_HARDENED == 1 || \
     ABSL_OPTION_HARDENED == 2)
TEST(ConstLimitsDeathTest, OutOfBoundsStateAccess) {
  VectorFst<StdArc> vfst;
  vfst.AddState();
  vfst.AddState();
  vfst.SetStart(0);
  vfst.AddArc(0, StdArc(1, 1, StdArc::Weight::One(), 1));
  vfst.SetFinal(1, StdArc::Weight::One());
  const ConstFst<StdArc> cfst(vfst);

  for (const StdArc::StateId bad_s : {kNoStateId, -100, cfst.NumStates()}) {
    EXPECT_DEATH((void)cfst.Final(bad_s), "");
    EXPECT_DEATH((void)cfst.NumArcs(bad_s), "");
    EXPECT_DEATH((void)cfst.NumInputEpsilons(bad_s), "");
    EXPECT_DEATH((void)cfst.NumOutputEpsilons(bad_s), "");
    EXPECT_DEATH((void)ArcIterator<ConstFst<StdArc>>(cfst, bad_s), "");
    EXPECT_DEATH(
        {
          ArcIteratorData<StdArc> data;
          cfst.InitArcIterator(bad_s, &data);
        },
        "");
  }
}

TEST(ConstLimitsDeathTest, ArcIteratorOutOfBoundsValue) {
  VectorFst<StdArc> vfst;
  vfst.AddState();
  vfst.AddState();
  vfst.SetStart(0);
  vfst.AddArc(0, StdArc(1, 1, StdArc::Weight::One(), 1));
  vfst.SetFinal(1, StdArc::Weight::One());
  const ConstFst<StdArc> cfst(vfst);

  EXPECT_DEATH(
      {
        ArcIterator<ConstFst<StdArc>> aiter(cfst, 1);
        (void)aiter.Value();
      },
      "");
  EXPECT_DEATH(
      {
        ArcIterator<ConstFst<StdArc>> aiter(cfst, 0);
        aiter.Next();
        (void)aiter.Value();
      },
      "");
  EXPECT_DEATH(
      {
        ArcIterator<ConstFst<StdArc>> aiter(cfst, 0);
        aiter.Seek(5);
        (void)aiter.Value();
      },
      "");
}
#endif

// VectorFst limits tests.

using StdVectorFstImpl = internal::VectorFstImpl<VectorState<StdArc>>;

FstHeader MakeVectorHeader(int64_t nstates, int64_t start) {
  FstHeader hdr;
  hdr.SetFstType("vector");
  hdr.SetArcType(StdArc::Type());
  hdr.SetVersion(2);
  hdr.SetNumStates(nstates);
  hdr.SetNumArcs(0);
  hdr.SetStart(start);
  return hdr;
}

TEST(VectorLimitsTest, MaxStatesTest) {
  for (const int64_t nstates :
       {StdVectorFstImpl::kMaxStates + 1, (int64_t{1} << 32) + 1,
        (int64_t{1} << 54) + 1}) {
    FstHeader hdr = MakeVectorHeader(nstates, /*start=*/0);
    std::istringstream iss;
    FstReadOptions opts;
    opts.header = &hdr;

    EXPECT_EQ(StdVectorFstImpl::Read(iss, opts), nullptr);
  }
}

TEST(VectorLimitsTest, NegativeNumStatesTest) {
  // Negative NumStates other than kNoStateId (-1) must be rejected before
  // ReserveStates converts it to size_t.
  FstHeader hdr = MakeVectorHeader(/*nstates=*/-2, /*start=*/kNoStateId);
  std::istringstream iss;
  FstReadOptions opts;
  opts.header = &hdr;

  EXPECT_EQ(StdVectorFstImpl::Read(iss, opts), nullptr);
}

TEST(VectorLimitsTest, LargeNumStatesTruncatedStreamTest) {
  // NumStates within [kMaxReserveStates + 1, kMaxStates] on a truncated stream
  // must cap upfront ReserveStates and fail cleanly with unexpected EOF rather
  // than OOMing.
  for (const int64_t nstates : {StdVectorFstImpl::kMaxReserveStates + 1,
                                StdVectorFstImpl::kMaxStates}) {
    FstHeader hdr = MakeVectorHeader(nstates, /*start=*/0);
    std::istringstream iss;
    FstReadOptions opts;
    opts.header = &hdr;

    EXPECT_EQ(StdVectorFstImpl::Read(iss, opts), nullptr);
  }
}

TEST(VectorLimitsTest, StartStateOutOfRangeTest) {
  {
    FstHeader hdr = MakeVectorHeader(/*nstates=*/0, /*start=*/0);
    std::istringstream iss;
    FstReadOptions opts;
    opts.header = &hdr;

    EXPECT_EQ(StdVectorFstImpl::Read(iss, opts), nullptr);
  }
  {
    // Start state < kNoStateId (-1) on an empty FST.
    FstHeader hdr = MakeVectorHeader(/*nstates=*/0, /*start=*/-2);
    std::istringstream iss;
    FstReadOptions opts;
    opts.header = &hdr;

    EXPECT_EQ(StdVectorFstImpl::Read(iss, opts), nullptr);
  }
  {
    // Out-of-range start states on a 1-state FST, including (1LL << 32) which
    // truncates to 0 if narrowed to int32_t StateId before validation.
    std::ostringstream oss;
    StdArc::Weight::One().Write(oss);
    const int64_t narcs = 0;
    oss.write(reinterpret_cast<const char*>(&narcs), sizeof(narcs));

    for (const int64_t nstates : {int64_t{1}, int64_t{kNoStateId}}) {
      for (const int64_t start : {int64_t{1}, int64_t{-2}, int64_t{1} << 32}) {
        FstHeader hdr = MakeVectorHeader(nstates, start);
        std::istringstream iss(oss.str());
        FstReadOptions opts;
        opts.header = &hdr;

        EXPECT_EQ(StdVectorFstImpl::Read(iss, opts), nullptr);
      }
    }
  }
}

}  // namespace
}  // namespace fst
