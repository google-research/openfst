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

#include "openfst/lib/merge-fst.h"

#include <limits>
#include <memory>
#include <sstream>
#include <vector>

#include "openfst/compat/file_path.h"
#include "gtest/gtest.h"
#include "absl/base/options.h"
#include "absl/container/flat_hash_map.h"
#include "absl/flags/flag.h"
#include "absl/flags/reflection.h"
#include "openfst/lib/arc.h"
#include "openfst/lib/equal.h"
#include "openfst/lib/fst.h"
#include "openfst/lib/util.h"
#include "openfst/lib/vector-fst.h"
#include "openfst/lib/verify.h"

namespace fst {
namespace {

class MergeFstTest : public ::testing::Test {
 protected:
  typedef StdArc::StateId StateId;
  typedef StdArc::Weight Weight;

  void SetUp() override {
    // Define state map.
    state_map_[0] = 0;
    state_map_[3] = 1;
    ref_  = { 0, kNoStateId, kNoStateId, 1};

    // Define "primary" Fst.
    for (int i = 0; i <= 2; ++i) primary_fst_.AddState();
    primary_fst_.SetStart(0);
    primary_fst_.AddArc(0, StdArc(1, 4, Weight(1.0F), 1));
    primary_fst_.AddArc(1, StdArc(2, 5, Weight(2.0F), 1));
    primary_fst_.AddArc(1, StdArc(3, 6, Weight(3.0F), 2));
    primary_fst_.SetFinal(2, Weight(4.0F));

    // Define "secondary" Fst.
    for (int i = 0; i <= 1; ++i) secondary_fst_.AddState();
    secondary_fst_.AddArc(0, StdArc(2, 7, Weight(1.0F), 3));
    secondary_fst_.AddArc(1, StdArc(3, 4, Weight(3.0F), 2));
    secondary_fst_.AddArc(1, StdArc(1, 8, Weight(2.0F), 3));

    // Define reference "merged" Fst.
    ref_fst_ = primary_fst_;
    ref_fst_.AddState();
    ref_fst_.AddArc(0, StdArc(2, 7, Weight(1.0F), 3));
    ref_fst_.AddArc(3, StdArc(3, 4, Weight(3.0F), 2));
    ref_fst_.AddArc(3, StdArc(1, 8, Weight(2.0F), 3));
  }

  void TearDown() override {
  }

  template <class M>
  void TestMergeFstType() {
    typedef MergeFst<StdArc, M> MergeFstType;
    // Tests Merge Fst construction.
    MergeFstType merg_fst(primary_fst_, secondary_fst_, state_map_);
    EXPECT_TRUE(Verify(merg_fst));
    ASSERT_TRUE(Equal(merg_fst, ref_fst_));

    // Tests Read/Write methods.
    merg_fst.Write(::testing::TempDir() + "/merge.fst");
    const auto* fst =
        MergeFstType::Read(JoinPath(::testing::TempDir(), "merge.fst"));
    ASSERT_TRUE(fst != nullptr) << "Failed to read merged FST";
    std::unique_ptr<const StdFst> read_fst(fst);
    EXPECT_TRUE(Verify(*read_fst));
    ASSERT_TRUE(Equal(*read_fst, ref_fst_));

    // Tests Copy() method.
    for (int i = 0; i < 2; ++i) {
      std::unique_ptr<const MergeFstType> copy_fst(merg_fst.Copy(i));
      ASSERT_TRUE(copy_fst.get() != nullptr);
      EXPECT_TRUE(Verify(*copy_fst));
      ASSERT_TRUE(Equal(*copy_fst, ref_fst_));
    }

    // Tests arc iterators.
    for (StdArc::StateId s = 0; s < ref_fst_.NumStates(); ++s) {
      ArcIterator<StdFst> aiter1(merg_fst, s);
      ArcIterator<MergeFstType> aiter2(merg_fst, s);
      for (; !aiter1.Done() || !aiter2.Done(); aiter1.Next(), aiter2.Next()) {
        ASSERT_TRUE(!aiter1.Done() && !aiter2.Done());
        EXPECT_EQ(aiter1.Value().ilabel,    aiter2.Value().ilabel);
        EXPECT_EQ(aiter1.Value().olabel,    aiter2.Value().olabel);
        EXPECT_EQ(aiter1.Value().weight,    aiter2.Value().weight);
        EXPECT_EQ(aiter1.Value().nextstate, aiter2.Value().nextstate);
        EXPECT_EQ(aiter1.Position(),        aiter2.Position());
      }
      EXPECT_TRUE(aiter1.Done());
      EXPECT_TRUE(aiter2.Done());
      for (int i = 0; i < ref_fst_.NumArcs(s); ++i) {
        aiter1.Seek(i);
        aiter2.Seek(i);
        EXPECT_EQ(aiter1.Position(), i);
        EXPECT_EQ(aiter2.Position(), i);
        EXPECT_EQ(aiter1.Value().ilabel,    aiter2.Value().ilabel);
        EXPECT_EQ(aiter1.Value().olabel,    aiter2.Value().olabel);
        EXPECT_EQ(aiter1.Value().weight,    aiter2.Value().weight);
        EXPECT_EQ(aiter1.Value().nextstate, aiter2.Value().nextstate);
      }
    }
  }

  absl::flat_hash_map<StateId, StateId> state_map_;
  std::vector<StateId> ref_;
  StdVectorFst primary_fst_;
  StdVectorFst secondary_fst_;
  StdVectorFst ref_fst_;
};

TEST_F(MergeFstTest, MergeStateMap) {
  HashMergeStateMap<StateId> hash_mst(state_map_);
  VectorMergeStateMap<StateId> vect_mst(state_map_, 3);
  FixedMergeStateMap<StateId> fixd_mst(3, 1);
  FixedMergeStateMap<StateId> fixe_mst(state_map_, 3);
  for (StdArc::StateId s = 0; s < 4; ++s) {
    EXPECT_EQ(hash_mst.Find(s), ref_[s]);
    EXPECT_EQ(vect_mst.Find(s), ref_[s]);
    EXPECT_EQ(fixd_mst.Find(s), ref_[s]);
    EXPECT_EQ(fixe_mst.Find(s), ref_[s]);
  }
}

TEST_F(MergeFstTest, HashMergeFst) {
  TestMergeFstType<HashMergeStateMap<StateId> >();
}

TEST_F(MergeFstTest, VectorMergeFst) {
  TestMergeFstType<VectorMergeStateMap<StateId> >();
}

TEST_F(MergeFstTest, FixedMergeFst) {
  TestMergeFstType<FixedMergeStateMap<StateId> >();
}

TEST_F(MergeFstTest, MergeStateMapNegativeStateReturnsNoStateId) {
  HashMergeStateMap<StateId> hash_mst(state_map_);
  VectorMergeStateMap<StateId> vect_mst(state_map_, 3);
  FixedMergeStateMap<StateId> fixd_mst(3, 1);
  FixedMergeStateMap<StateId> fixe_mst(state_map_, 3);
  for (const StateId s : {kNoStateId, -2, -100}) {
    EXPECT_EQ(hash_mst.Find(s), kNoStateId);
    EXPECT_EQ(vect_mst.Find(s), kNoStateId);
    EXPECT_EQ(fixd_mst.Find(s), kNoStateId);
    EXPECT_EQ(fixe_mst.Find(s), kNoStateId);
  }
}

TEST_F(MergeFstTest, ReadEmptySecondaryFst) {
  StdVectorFst empty_secondary;
  absl::flat_hash_map<StateId, StateId> empty_map;
  auto verify_roundtrip = [&](auto type_tag) {
    using M = decltype(type_tag);
    using MergeFstType = MergeFst<StdArc, M>;
    MergeFstType merged(primary_fst_, empty_secondary, empty_map);
    std::stringstream strm;
    ASSERT_TRUE(merged.Write(strm, FstWriteOptions()));
    std::unique_ptr<const MergeFstType> read_fst(
        MergeFstType::Read(strm, FstReadOptions()));
    ASSERT_NE(read_fst, nullptr);
    EXPECT_TRUE(Verify(*read_fst));
    EXPECT_TRUE(Equal(*read_fst, primary_fst_));
  };
  verify_roundtrip(HashMergeStateMap<StateId>(empty_map));
  verify_roundtrip(VectorMergeStateMap<StateId>(empty_map, 3));
  verify_roundtrip(FixedMergeStateMap<StateId>(empty_map, 3));
}

TEST_F(MergeFstTest, ReadRejectsNegativeSecondaryNextState) {
  StdVectorFst bad_secondary;
  bad_secondary.AddState();
  bad_secondary.AddArc(0, StdArc(1, 1, Weight::One(), -2));
  absl::flat_hash_map<StateId, StateId> bad_map{{0, 0}};
  MergeFst<StdArc, HashMergeStateMap<StateId>> merged(primary_fst_,
                                                      bad_secondary, bad_map);
  std::stringstream strm;
  ASSERT_TRUE(merged.Write(strm, FstWriteOptions()));
  std::unique_ptr<const MergeFst<StdArc, HashMergeStateMap<StateId>>> read_fst(
      MergeFst<StdArc, HashMergeStateMap<StateId>>::Read(strm,
                                                         FstReadOptions()));
  EXPECT_EQ(read_fst, nullptr);
}

TEST_F(MergeFstTest, VectorMergeStateMapReadValidation) {
  // Negative non-kNoStateId entry in states_ must be rejected.
  {
    std::stringstream strm;
    WriteType(strm, std::vector<StateId>{-2});
    WriteType(strm, StateId{3});
    WriteType(strm, StateId{1});
    std::unique_ptr<VectorMergeStateMap<StateId>> m(
        VectorMergeStateMap<StateId>::Read(strm));
    EXPECT_EQ(m, nullptr);
  }
  // states_.size() > primary_num_states must be rejected.
  {
    std::stringstream strm;
    WriteType(strm, std::vector<StateId>{0, kNoStateId, kNoStateId, 1});
    WriteType(strm, StateId{3});
    WriteType(strm, StateId{1});
    std::unique_ptr<VectorMergeStateMap<StateId>> m(
        VectorMergeStateMap<StateId>::Read(strm));
    EXPECT_EQ(m, nullptr);
  }
}

TEST_F(MergeFstTest, ReadRejectsOutOfRangeHeaderAndStateMap) {
  using MergeFstType = MergeFst<StdArc, HashMergeStateMap<StateId>>;
  // Header num_states larger than primary + secondary must be rejected.
  {
    std::stringstream strm;
    FstHeader hdr;
    hdr.SetFstType("merge");
    hdr.SetArcType(StdArc::Type());
    hdr.SetVersion(1);
    hdr.SetNumStates(100);
    ASSERT_TRUE(hdr.Write(strm, ""));
    HashMergeStateMap<StateId> sm(state_map_);
    ASSERT_TRUE(sm.Write(strm));
    FstWriteOptions fopts;
    fopts.write_header = true;
    ASSERT_TRUE(primary_fst_.Write(strm, fopts));
    ASSERT_TRUE(secondary_fst_.Write(strm, fopts));
    std::unique_ptr<const MergeFstType> read_fst(
        MergeFstType::Read(strm, FstReadOptions()));
    EXPECT_EQ(read_fst, nullptr);
  }
  // State map pointing past secondary_fst_->NumStates() must be rejected.
  {
    std::stringstream strm;
    FstHeader hdr;
    hdr.SetFstType("merge");
    hdr.SetArcType(StdArc::Type());
    hdr.SetVersion(1);
    hdr.SetNumStates(4);
    ASSERT_TRUE(hdr.Write(strm, ""));
    absl::flat_hash_map<StateId, StateId> bad_map{{0, 0}, {3, 99}};
    HashMergeStateMap<StateId> sm(bad_map);
    ASSERT_TRUE(sm.Write(strm));
    FstWriteOptions fopts;
    fopts.write_header = true;
    ASSERT_TRUE(primary_fst_.Write(strm, fopts));
    ASSERT_TRUE(secondary_fst_.Write(strm, fopts));
    std::unique_ptr<const MergeFstType> read_fst(
        MergeFstType::Read(strm, FstReadOptions()));
    EXPECT_EQ(read_fst, nullptr);
  }
}

TEST_F(MergeFstTest, FixedMergeStateMapRejectsInvalidSecondaryState) {
  absl::FlagSaver flag_saver;
  absl::SetFlag(&FLAGS_fst_error_fatal, false);

  absl::flat_hash_map<StateId, StateId> bad_map{
      {3, std::numeric_limits<StateId>::min()}};
  FixedMergeStateMap<StateId> m(bad_map, 3);
  EXPECT_EQ(m.Find(0), kNoStateId);
  EXPECT_EQ(m.Find(-1), kNoStateId);

  // Only merged primary states leave shift == kNoStateId; num_merged_states_
  // must remain 0 rather than being set to -1.
  absl::flat_hash_map<StateId, StateId> merged_only{{0, 0}};
  FixedMergeStateMap<StateId> m2(merged_only, 3);
  EXPECT_EQ(m2.Find(0), kNoStateId);
  EXPECT_EQ(m2.Find(3), 0);
}

TEST_F(MergeFstTest, ArcIteratorPositionAndSeekEdgeCases) {
  using MergeFstType = MergeFst<StdArc, HashMergeStateMap<StateId>>;
  MergeFstType merged(primary_fst_, secondary_fst_, state_map_);

  // Primary-only state 1 has 2 arcs and no secondary iterator.
  ArcIterator<MergeFstType> primary_only(merged, 1);
  primary_only.Seek(2);
  EXPECT_TRUE(primary_only.Done());
  EXPECT_EQ(primary_only.Position(), 2);

  // Merged state 0 has 1 primary arc followed by 1 secondary arc. Seeking into
  // the secondary portion and then back into primary must reset the secondary
  // iterator so subsequent Next() calls still visit the secondary arc.
  ArcIterator<MergeFstType> merged_iter(merged, 0);
  merged_iter.Seek(1);
  ASSERT_FALSE(merged_iter.Done());
  EXPECT_EQ(merged_iter.Value().ilabel, 2);
  merged_iter.Next();
  EXPECT_TRUE(merged_iter.Done());

  merged_iter.Seek(0);
  ASSERT_FALSE(merged_iter.Done());
  EXPECT_EQ(merged_iter.Value().ilabel, 1);
  merged_iter.Next();
  ASSERT_FALSE(merged_iter.Done());
  EXPECT_EQ(merged_iter.Value().ilabel, 2);
}

#if defined(GTEST_HAS_DEATH_TEST) &&                  \
    (!defined(NDEBUG) || ABSL_OPTION_HARDENED == 1 || \
     ABSL_OPTION_HARDENED == 2)
using MergeFstDeathTest = MergeFstTest;

TEST_F(MergeFstDeathTest, VectorMergeStateMapRejectsNegativeInput) {
  absl::flat_hash_map<StateId, StateId> neg_key{{-1, 0}};
  EXPECT_DEATH((void)VectorMergeStateMap<StateId>(neg_key, 3), "");
  EXPECT_DEATH((void)VectorMergeStateMap<StateId>(state_map_, -1), "");
}

TEST_F(MergeFstDeathTest, RejectsNegativeStateId) {
  using MergeFstType = MergeFst<StdArc, VectorMergeStateMap<StateId>>;
  MergeFstType merged(primary_fst_, secondary_fst_, state_map_);
  EXPECT_DEATH((void)merged.Final(kNoStateId), "");
  EXPECT_DEATH((void)merged.NumArcs(kNoStateId), "");
  EXPECT_DEATH((void)merged.NumInputEpsilons(-2), "");
  EXPECT_DEATH((void)merged.NumOutputEpsilons(-2), "");
  EXPECT_DEATH((void)ArcIterator<StdFst>(merged, kNoStateId), "");
  EXPECT_DEATH((void)ArcIterator<MergeFstType>(merged, -2), "");
}
#endif

}  // namespace
}  // namespace fst
