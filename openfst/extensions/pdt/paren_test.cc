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
// Unit test for parenthesis utitlities

#include "openfst/extensions/pdt/paren.h"

#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "openfst/compat/file_path.h"
#include "gtest/gtest.h"
#include "absl/base/options.h"
#include "absl/flags/flag.h"
#include "absl/flags/reflection.h"
#include "absl/strings/string_view.h"
#include "absl/types/span.h"
#include "openfst/lib/arc.h"
#include "openfst/lib/util.h"
#include "openfst/lib/vector-fst.h"

namespace fst {
namespace internal {
namespace {

using Arc = StdArc;
using Label = StdArc::Label;
using StateId = StdArc::StateId;
using Weight = StdArc::Weight;

constexpr absl::string_view kTestDir =
    "openfst/extensions/pdt/testdata";

class ParenTest : public testing::Test {
 protected:
  void SetUp() override {
    const std::string paren_fst1_name =
        JoinPath(std::string("."), kTestDir, "p1.fst");
    const std::string parens_name =
        JoinPath(std::string("."), kTestDir, "pparen.pairs");

    pfst1_.reset(VectorFst<Arc>::Read(paren_fst1_name));

    ASSERT_TRUE(ReadLabelPairs(parens_name, &parens_));
  }

  bool ParenReach(const PdtParenReachable<Arc>& reachable, StateId s,
                  int paren_id) {
    for (auto paren_iter = reachable.FindParens(s); !paren_iter.Done();
         paren_iter.Next()) {
      if (paren_iter.Value() == paren_id) return true;
    }
    return false;
  }

  absl::FlagSaver flag_saver_;
  std::unique_ptr<VectorFst<Arc>> pfst1_;
  std::vector<std::pair<Label, Label>> parens_;
};

TEST_F(ParenTest, ParenReachTest) {
  PdtParenReachable<Arc> reachable(*pfst1_, parens_, true);
  ASSERT_FALSE(ParenReach(reachable, 0, 0));
  ASSERT_FALSE(ParenReach(reachable, 0, 1));
  ASSERT_FALSE(ParenReach(reachable, 1, 0));
  ASSERT_FALSE(ParenReach(reachable, 1, 1));

  ASSERT_TRUE(ParenReach(reachable, 2, 0));
  ASSERT_TRUE(ParenReach(reachable, 2, 1));
  ASSERT_TRUE(ParenReach(reachable, 3, 0));
  ASSERT_TRUE(ParenReach(reachable, 3, 1));
  ASSERT_TRUE(ParenReach(reachable, 4, 0));
  ASSERT_TRUE(ParenReach(reachable, 4, 1));
  ASSERT_TRUE(ParenReach(reachable, 5, 0));
  ASSERT_TRUE(ParenReach(reachable, 5, 1));

  ASSERT_FALSE(ParenReach(reachable, 6, 0));
  ASSERT_FALSE(ParenReach(reachable, 6, 1));

  ASSERT_FALSE(ParenReach(reachable, 7, 0));
  ASSERT_TRUE(ParenReach(reachable, 7, 1));

  ASSERT_FALSE(ParenReach(reachable, 8, 0));
  ASSERT_FALSE(ParenReach(reachable, 8, 1));
  ASSERT_FALSE(ParenReach(reachable, 9, 0));
  ASSERT_FALSE(ParenReach(reachable, 9, 1));
  ASSERT_FALSE(ParenReach(reachable, 10, 0));
  ASSERT_FALSE(ParenReach(reachable, 10, 1));
}

TEST_F(ParenTest, DuplicateParenthesesSetsError) {
  absl::SetFlag(&FLAGS_fst_error_fatal, false);

  for (const auto& bad_parens :
       std::vector<std::vector<std::pair<Label, Label>>>{
           {{10, 10}},
           {{10, 11}, {10, 12}},
           {{10, 11}, {12, 11}},
           {{10, 11}, {11, 12}}}) {
    PdtParenReachable<Arc> reachable(*pfst1_, bad_parens, true);
    EXPECT_TRUE(reachable.Error());
  }
}

// Verifies FinishInsert treats open parens without matching close parens as
// empty close sets while preserving balanced siblings at the same state.
TEST(PdtBalanceDataTest, FinishInsertUnbalancedOpenParen) {
  PdtBalanceData<Arc> bd;
  bd.OpenInsert(/*paren_id=*/0, /*open_dest=*/1);
  bd.OpenInsert(/*paren_id=*/1, /*open_dest=*/1);
  bd.CloseInsert(/*paren_id=*/1, /*open_dest=*/1, /*close_source=*/2);

  bd.FinishInsert(/*open_dest=*/1);

  EXPECT_TRUE(bd.Find(/*paren_id=*/0, /*open_dest=*/1).Done());
  auto iter = bd.Find(/*paren_id=*/1, /*open_dest=*/1);
  ASSERT_FALSE(iter.Done());
  EXPECT_EQ(iter.Element(), 2);
  iter.Next();
  EXPECT_TRUE(iter.Done());
}

// Verifies Clear() resets both pending open parens and finalized close sets so
// the balance data can be reused cleanly.
TEST(PdtBalanceDataTest, ClearResetsAllState) {
  PdtBalanceData<Arc> bd;
  // Finalized entry in close_source_map_ / close_source_sets_.
  bd.OpenInsert(/*paren_id=*/0, /*open_dest=*/1);
  bd.CloseInsert(/*paren_id=*/0, /*open_dest=*/1, /*close_source=*/2);
  bd.FinishInsert(/*open_dest=*/1);
  // Pending entry in open_paren_set_, open_paren_map_, and close_paren_map_.
  bd.OpenInsert(/*paren_id=*/1, /*open_dest=*/3);
  bd.CloseInsert(/*paren_id=*/1, /*open_dest=*/3, /*close_source=*/99);

  bd.Clear();

  EXPECT_TRUE(bd.Find(/*paren_id=*/0, /*open_dest=*/1).Done());
  std::unique_ptr<PdtBalanceData<Arc>> rev(bd.Reverse(5, 1, 0));
  EXPECT_TRUE(rev->Find(/*paren_id=*/0, /*open_dest=*/2).Done());

  // Re-inserting the previously pending key must succeed because
  // open_paren_set_ and close_paren_map_ were cleared.
  bd.OpenInsert(/*paren_id=*/1, /*open_dest=*/3);
  bd.CloseInsert(/*paren_id=*/1, /*open_dest=*/3, /*close_source=*/4);
  bd.FinishInsert(/*open_dest=*/3);
  auto iter = bd.Find(/*paren_id=*/1, /*open_dest=*/3);
  ASSERT_FALSE(iter.Done());
  EXPECT_EQ(iter.Element(), 4);
  iter.Next();
  EXPECT_TRUE(iter.Done());

  // Prior key (0, 1) must stay empty after close_source_sets_ reuses ID 0.
  EXPECT_TRUE(bd.Find(/*paren_id=*/0, /*open_dest=*/1).Done());

  // Re-inserting the previously finalized key must return the new close set.
  bd.OpenInsert(/*paren_id=*/0, /*open_dest=*/1);
  bd.CloseInsert(/*paren_id=*/0, /*open_dest=*/1, /*close_source=*/5);
  bd.FinishInsert(/*open_dest=*/1);
  auto iter2 = bd.Find(/*paren_id=*/0, /*open_dest=*/1);
  ASSERT_FALSE(iter2.Done());
  EXPECT_EQ(iter2.Element(), 5);
  iter2.Next();
  EXPECT_TRUE(iter2.Done());
}

TEST(SpanIteratorTest, EmptyAndIterationAndReset) {
  SpanIterator<int> empty;
  EXPECT_TRUE(empty.Done());

  const std::vector<int> values = {10, 20, 30};
  SpanIterator<int> iter(values);
  ASSERT_FALSE(iter.Done());
  EXPECT_EQ(iter.Value(), 10);
  iter.Next();
  ASSERT_FALSE(iter.Done());
  EXPECT_EQ(iter.Value(), 20);
  iter.Next();
  ASSERT_FALSE(iter.Done());
  EXPECT_EQ(iter.Value(), 30);
  iter.Next();
  EXPECT_TRUE(iter.Done());

  iter.Reset();
  ASSERT_FALSE(iter.Done());
  EXPECT_EQ(iter.Value(), 10);
}

#if defined(GTEST_HAS_DEATH_TEST) &&                  \
    (!defined(NDEBUG) || ABSL_OPTION_HARDENED == 1 || \
     ABSL_OPTION_HARDENED == 2)
TEST(SpanIteratorDeathTest, ValueWhenDoneAborts) {
  SpanIterator<int> empty;
  EXPECT_DEATH((void)empty.Value(), "");

  const std::vector<int> values = {1};
  SpanIterator<int> iter(values);
  iter.Next();
  ASSERT_TRUE(iter.Done());
  EXPECT_DEATH((void)iter.Value(), "");
}
#endif

}  // namespace
}  // namespace internal
}  // namespace fst
