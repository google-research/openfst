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
// Unit test for ShortestPath.

#include "openfst/extensions/pdt/shortest-path.h"

#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "openfst/compat/file_path.h"
#include "gtest/gtest.h"
#include "absl/flags/flag.h"
#include "absl/flags/reflection.h"
#include "absl/strings/string_view.h"
#include "openfst/lib/arc.h"
#include "openfst/lib/equal.h"
#include "openfst/lib/fst.h"
#include "openfst/lib/properties.h"
#include "openfst/lib/topsort.h"
#include "openfst/lib/util.h"
#include "openfst/lib/vector-fst.h"
#include "openfst/lib/verify.h"

namespace fst {
namespace {

using Arc = StdArc;
using Label = Arc::Label;
using StateId = Arc::StateId;
using Weight = Arc::Weight;

constexpr absl::string_view kTestDir =
    "openfst/extensions/pdt/testdata";

class ShortestPathTest : public testing::Test {
 protected:
  void SetUp() override {
    const std::string shortest_path1_name =
        JoinPath(std::string("."), kTestDir, "sp1.fst");
    const std::string shortest_path2_name =
        JoinPath(std::string("."), kTestDir, "sp2.fst");
    const std::string shortest_path3_name =
        JoinPath(std::string("."), kTestDir, "sp3.fst");
    const std::string shortest_path4_name =
        JoinPath(std::string("."), kTestDir, "sp4.fst");

    const std::string parens_name =
        JoinPath(std::string("."), kTestDir, "spparen.pairs");

    spfst1_.reset(VectorFst<Arc>::Read(shortest_path1_name));
    spfst2_.reset(VectorFst<Arc>::Read(shortest_path2_name));
    spfst3_.reset(VectorFst<Arc>::Read(shortest_path3_name));
    spfst4_.reset(VectorFst<Arc>::Read(shortest_path4_name));

    ASSERT_TRUE(ReadLabelPairs(parens_name, &parens_));
  }

  absl::FlagSaver flag_saver_;
  std::unique_ptr<const VectorFst<Arc>> spfst1_;
  std::unique_ptr<const VectorFst<Arc>> spfst2_;
  std::unique_ptr<const VectorFst<Arc>> spfst3_;
  std::unique_ptr<const VectorFst<Arc>> spfst4_;
  std::vector<std::pair<Label, Label>> parens_;
};

// PDT with single-state paren sources
TEST_F(ShortestPathTest, SingleShortestPath) {
  VectorFst<Arc> path;
  ShortestPath(*spfst1_, parens_, &path);
  ASSERT_TRUE(Verify(path));
  ASSERT_TRUE(Equal(*spfst2_, path));
}

// PDT with multi-state paren sources
TEST_F(ShortestPathTest, MultiShortestPath) {
  VectorFst<Arc> path;
  ShortestPath(*spfst3_, parens_, &path);
  ASSERT_TRUE(Verify(path));
  ASSERT_TRUE(Equal(*spfst4_, path));
}

TEST_F(ShortestPathTest, FinishedParenSearchDataCache) {
  using SpData = internal::PdtShortestPathData<Arc>;
  using SearchState = SpData::SearchState;
  using ParenSpec = SpData::ParenSpec;

  SpData sp_data(/*gc=*/false);
  const SearchState s(0, 0);
  const ParenSpec p1(1, 0, 1);
  const ParenSpec p2(2, 0, 2);

  sp_data.SetDistance(s, Weight(1.5F));
  sp_data.SetDistance(p1, Weight(2.5F));
  sp_data.SetParent(p1, SearchState(3, 0));
  sp_data.SetDistance(p2, Weight(4.5F));
  sp_data.SetParent(p2, SearchState(4, 0));
  sp_data.Finish();

  // Prime state_ / state_data_ with s, then look up p1 (a miss on paren_ since
  // p2 was accessed last before Finish()).
  EXPECT_EQ(sp_data.Distance(s), Weight(1.5F));
  EXPECT_EQ(sp_data.Distance(p1), Weight(2.5F));
  // Repeat lookup of p1 hits the paren == paren_ cache; lookup of s hits the
  // s == state_ cache.
  EXPECT_EQ(sp_data.Distance(p1), Weight(2.5F));
  EXPECT_EQ(sp_data.Parent(p1), SearchState(3, 0));
  EXPECT_EQ(sp_data.Distance(s), Weight(1.5F));
}

TEST_F(ShortestPathTest, DuplicateParenthesesSetsError) {
  absl::SetFlag(&FLAGS_fst_error_fatal, false);

  for (const auto& bad_parens :
       std::vector<std::vector<std::pair<Label, Label>>>{
           {{10, 10}}, {{10, 11}, {10, 12}}}) {
    VectorFst<Arc> path;
    ShortestPath(*spfst1_, bad_parens, &path);
    EXPECT_TRUE(path.Properties(kError, true));
  }
}

// Verifies ShortestPath ignores dead-end unbalanced open-paren branches
// instead of aborting in PdtBalanceData::FinishInsert.
TEST_F(ShortestPathTest, UnbalancedOpenParenDoesNotAbort) {
  const std::vector<std::pair<Label, Label>> parens = {{10, 11}};

  // PDT with a lower-weight unbalanced open-paren branch and a valid path.
  {
    VectorFst<Arc> pfst;
    const auto s0 = pfst.AddState();
    const auto s1 = pfst.AddState();
    const auto s2 = pfst.AddState();
    const auto s3 = pfst.AddState();
    pfst.SetStart(s0);
    pfst.SetFinal(s2, Weight::One());
    pfst.SetFinal(s3, Weight::One());
    pfst.AddArc(s0, Arc(10, 10, Weight(0.1f), s1));
    pfst.AddArc(s1, Arc(1, 1, Weight(0.1f), s2));
    pfst.AddArc(s0, Arc(2, 2, Weight(1.0f), s3));

    VectorFst<Arc> path;
    ShortestPath(pfst, parens, &path);
    ASSERT_TRUE(Verify(path));
    EXPECT_FALSE(path.Properties(kError, true));
    TopSort(&path);

    VectorFst<Arc> expected;
    const auto e0 = expected.AddState();
    const auto e1 = expected.AddState();
    expected.SetStart(e0);
    expected.SetFinal(e1, Weight::One());
    expected.AddArc(e0, Arc(2, 2, Weight(1.0f), e1));
    EXPECT_TRUE(Equal(expected, path));
  }

  // PDT whose only path has an unbalanced open parenthesis yields empty FST.
  {
    VectorFst<Arc> pfst;
    const auto s0 = pfst.AddState();
    const auto s1 = pfst.AddState();
    pfst.SetStart(s0);
    pfst.SetFinal(s1, Weight::One());
    pfst.AddArc(s0, Arc(10, 10, Weight(0.5f), s1));

    VectorFst<Arc> path;
    ShortestPath(pfst, parens, &path);
    ASSERT_TRUE(Verify(path));
    EXPECT_FALSE(path.Properties(kError, true));
    EXPECT_EQ(path.NumStates(), 0);
    EXPECT_EQ(path.Start(), kNoStateId);
  }
}

}  // namespace
}  // namespace fst
