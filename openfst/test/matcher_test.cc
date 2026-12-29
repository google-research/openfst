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
// Unit test for composition matchers.

#include "openfst/lib/matcher.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include "openfst/compat/file_path.h"
#include "gtest/gtest.h"
#include "absl/flags/flag.h"
#include "absl/flags/reflection.h"
#include "openfst/lib/add-on.h"
#include "openfst/lib/arc.h"
#include "openfst/lib/arcsort.h"
#include "openfst/lib/cache.h"
#include "openfst/lib/compact-fst.h"
#include "openfst/lib/compose-filter.h"
#include "openfst/lib/compose.h"
#include "openfst/lib/const-fst.h"
#include "openfst/lib/equal.h"
#include "openfst/lib/fst.h"
#include "openfst/lib/lookahead-filter.h"
#include "openfst/lib/lookahead-matcher.h"
#include "openfst/lib/matcher-fst.h"
#include "openfst/lib/properties.h"
#include "openfst/lib/relabel.h"
#include "openfst/lib/symbol-table.h"
#include "openfst/lib/util.h"
#include "openfst/lib/vector-fst.h"
#include "openfst/lib/verify.h"

namespace fst {
namespace {

using Arc = StdArc;
using StateId = Arc::StateId;
using Weight = Arc::Weight;
using Label = Arc::Label;

using TestRhoMatcher = RhoMatcher<Matcher<Fst<Arc>>>;
using TestSigmaMatcher = SigmaMatcher<Matcher<Fst<Arc>>>;
using TestPhiMatcher = PhiMatcher<Matcher<Fst<Arc>>>;
using TestMultiEpsMatcher = MultiEpsMatcher<Matcher<Fst<Arc>>>;

inline constexpr char kCustomDataMatcherFstName[] = "custom_data_matcher_fst";

struct CustomMatcherData : AddOnPair<NullAddOn, NullAddOn> {
  using AddOnPair::AddOnPair;
};

struct CustomMatcherFstInit {
  template <class Impl>
  explicit CustomMatcherFstInit(std::shared_ptr<Impl>*) {}
};

using TestMultiEpsFilter =
    MultiEpsFilter<SequenceComposeFilter<TestMultiEpsMatcher>>;

// Special label used alternatively to represent Phi, Rho or Sigma transitions.
constexpr int kSpecialLabel = -2;

class MatcherTest : public testing::Test {
 protected:
  void SetUp() override {
    const std::string path =
        JoinPath(std::string("."),
                       "openfst/test/testdata/matcher");
    const std::string matcher1_name = JoinPath(path, "m1.fst");
    const std::string matcher2_name = JoinPath(path, "m2.fst");
    const std::string matcher3_name = JoinPath(path, "m3.fst");
    const std::string matcher4_name = JoinPath(path, "m4.fst");
    const std::string matcher5_name = JoinPath(path, "m5.fst");
    const std::string matcher6_name = JoinPath(path, "m6.fst");
    const std::string matcher7_name = JoinPath(path, "m7.fst");
    const std::string matcher8_name = JoinPath(path, "m8.fst");
    const std::string matcher9_name = JoinPath(path, "m9.fst");
    const std::string matcher10_name = JoinPath(path, "m10.fst");
    const std::string matcher11_name = JoinPath(path, "m11.fst");
    const std::string matcher12_name = JoinPath(path, "m12.fst");
    const std::string matcher13_name = JoinPath(path, "m13.fst");
    const std::string matcher14_name = JoinPath(path, "m14.fst");
    const std::string lm_name = JoinPath(path, "lm.fst");
    const std::string a_name = JoinPath(path, "a.fst");
    const std::string bb_name = JoinPath(path, "bb.fst");
    const std::string a_bb_name = JoinPath(path, "a_bb.fst");
    const std::string lm_a_name = JoinPath(path, "lm.a.fst");
    const std::string lm_bb_name = JoinPath(path, "lm.bb.fst");
    const std::string lm_a_bb_name = JoinPath(path, "lm.a_bb.fst");

    mfst1_.reset(VectorFst<Arc>::Read(matcher1_name));
    mfst2_.reset(VectorFst<Arc>::Read(matcher2_name));
    mfst3_.reset(VectorFst<Arc>::Read(matcher3_name));
    mfst4_.reset(VectorFst<Arc>::Read(matcher4_name));
    mfst5_.reset(VectorFst<Arc>::Read(matcher5_name));
    mfst6_.reset(VectorFst<Arc>::Read(matcher6_name));
    mfst7_.reset(VectorFst<Arc>::Read(matcher7_name));
    mfst8_.reset(VectorFst<Arc>::Read(matcher8_name));
    mfst9_.reset(VectorFst<Arc>::Read(matcher9_name));
    mfst10_.reset(VectorFst<Arc>::Read(matcher10_name));
    mfst11_.reset(VectorFst<Arc>::Read(matcher11_name));
    mfst12_.reset(VectorFst<Arc>::Read(matcher12_name));
    mfst13_.reset(VectorFst<Arc>::Read(matcher13_name));
    mfst14_.reset(VectorFst<Arc>::Read(matcher14_name));
    lm_fst_.reset(VectorFst<Arc>::Read(lm_name));
    a_fst_.reset(VectorFst<Arc>::Read(a_name));
    bb_fst_.reset(VectorFst<Arc>::Read(bb_name));
    a_bb_fst_.reset(VectorFst<Arc>::Read(a_bb_name));
    lm_a_fst_.reset(VectorFst<Arc>::Read(lm_a_name));
    lm_bb_fst_.reset(VectorFst<Arc>::Read(lm_bb_name));
    lm_a_bb_fst_.reset(VectorFst<Arc>::Read(lm_a_bb_name));

    // Renames label '1000' to kSpecialLabel (trick needed to bypass the
    // requirement that all labels be non-negative in order for
    // fstcompile to succeed).
    std::vector<std::pair<Label, Label>> relabel;
    relabel.push_back(std::make_pair(1000, kSpecialLabel));
    Relabel(mfst2_.get(), relabel, relabel);
    ILabelCompare<Arc> ic;
    ArcSort(mfst2_.get(), ic);
  }

  template <class Matcher>
  void IterateAndMatch(const typename Matcher::FST& fst,
                       Matcher* matcher) const {
    for (StateIterator<Fst<Arc>> siter(fst); !siter.Done(); siter.Next()) {
      const auto s = siter.Value();
      matcher->SetState(s);
      EXPECT_TRUE(matcher->Find(0));
      EXPECT_FALSE(matcher->Done());
      matcher->Next();
      typename Arc::Label label = kNoLabel;
      typename Arc::Label max_label = 0;
      for (ArcIterator<Fst<Arc>> aiter(fst, s); !aiter.Done(); aiter.Next()) {
        const Arc& arc = aiter.Value();
        if (arc.ilabel > max_label) max_label = arc.ilabel;
        if (aiter.Position() == 0) {
          EXPECT_TRUE((arc.ilabel == 0) == !matcher->Done());
          label = arc.ilabel;
          EXPECT_TRUE(matcher->Find(label == 0 ? kNoLabel : label));
        } else if (label != arc.ilabel) {
          EXPECT_TRUE(matcher->Done());
          label = arc.ilabel;
          EXPECT_TRUE(matcher->Find(label == 0 ? kNoLabel : label));
        }
        EXPECT_TRUE(!matcher->Done());
        EXPECT_EQ(matcher->Value().ilabel, arc.ilabel);
        matcher->Next();
      }
      EXPECT_FALSE(matcher->Find(max_label + 1));
      EXPECT_EQ(matcher->Final(s), fst.Final(s));
    }
  }

  template <class Matcher>
  void IterativeTest(const typename Matcher::FST& fst, int count) const {
    Matcher matcher(fst, MATCH_INPUT);
    EXPECT_EQ(matcher.Type(true), MATCH_INPUT);
    for (int i = 0; i < count; ++i) {
      IterateAndMatch(fst, &matcher);
      std::unique_ptr<Matcher> matcherp(new Matcher(matcher, /*safe=*/false));
      IterateAndMatch(fst, matcherp.get());
      matcherp.reset(new Matcher(matcher, /*safe=*/true));
      IterateAndMatch(fst, matcherp.get());
    }
  }

  std::unique_ptr<const VectorFst<Arc>> mfst1_;
  std::unique_ptr<VectorFst<Arc>> mfst2_;
  std::unique_ptr<const VectorFst<Arc>> mfst3_;
  std::unique_ptr<const VectorFst<Arc>> mfst4_;
  std::unique_ptr<const VectorFst<Arc>> mfst5_;
  std::unique_ptr<const VectorFst<Arc>> mfst6_;
  std::unique_ptr<const VectorFst<Arc>> mfst7_;
  std::unique_ptr<const VectorFst<Arc>> mfst8_;
  std::unique_ptr<const VectorFst<Arc>> mfst9_;
  std::unique_ptr<const VectorFst<Arc>> mfst10_;
  std::unique_ptr<const VectorFst<Arc>> mfst11_;
  std::unique_ptr<const VectorFst<Arc>> mfst12_;
  std::unique_ptr<const VectorFst<Arc>> mfst13_;
  std::unique_ptr<const VectorFst<Arc>> mfst14_;

  std::unique_ptr<VectorFst<Arc>> lm_fst_;
  std::unique_ptr<const VectorFst<Arc>> a_fst_;
  std::unique_ptr<const VectorFst<Arc>> bb_fst_;
  std::unique_ptr<const VectorFst<Arc>> a_bb_fst_;
  std::unique_ptr<const VectorFst<Arc>> lm_a_fst_;
  std::unique_ptr<const VectorFst<Arc>> lm_bb_fst_;
  std::unique_ptr<const VectorFst<Arc>> lm_a_bb_fst_;

 private:
  const absl::FlagSaver fs_;
};

TEST_F(MatcherTest, ComposeWithRhoMatcher) {
  ComposeFst<Arc> cfst(
      *mfst1_, *mfst2_,
      ComposeFstOptions<Arc, TestRhoMatcher>(
          CacheOptions(), new TestRhoMatcher(*mfst1_, MATCH_NONE, kNoLabel),
          new TestRhoMatcher(*mfst2_, MATCH_INPUT, kSpecialLabel)));
  ASSERT_TRUE(Verify(cfst));
  ASSERT_TRUE(Equal(*mfst3_, cfst));

  // To use the MatcherBase pointers during composition, instantiate
  // ComposeFstOptions with the Matcher<Fst<Arc>> template parameter
  MatcherBase<StdArc>* base_ptr1 =
      new TestRhoMatcher(*mfst1_, MATCH_NONE, kNoLabel);
  MatcherBase<StdArc>* base_ptr2 =
      new TestRhoMatcher(*mfst2_, MATCH_INPUT, kSpecialLabel);
  ComposeFst<Arc> cfst2(*mfst1_, *mfst2_,
                        ComposeFstOptions<Arc, Matcher<Fst<Arc>>>(
                            CacheOptions(), new Matcher<Fst<Arc>>(base_ptr1),
                            new Matcher<Fst<Arc>>(base_ptr2)));
  ASSERT_TRUE(Verify(cfst2));
  ASSERT_TRUE(Equal(*mfst3_, cfst2));

  ComposeFst<Arc> cfst3(
      *mfst10_, *mfst11_,
      ComposeFstOptions<Arc, TestRhoMatcher>(
          CacheOptions(),
          new TestRhoMatcher(*mfst10_, MATCH_OUTPUT, kSpecialLabel),
          new TestRhoMatcher(*mfst11_, MATCH_INPUT, kSpecialLabel)));
  ASSERT_TRUE(Verify(cfst3));
  ASSERT_TRUE(Equal(*mfst12_, cfst3));

  // When a RhoMatcher with rho_label == kNoLabel is used in a MATCH_BOTH
  // composition (paired with a MATCH_INPUT RhoMatcher), Priority(s) must not
  // call Find(kNoLabel) and mistake an epsilon arc for a rho transition.
  VectorFst<Arc> eps_fst;
  eps_fst.AddStates(2);
  eps_fst.SetStart(0);
  eps_fst.SetFinal(1, Weight::One());
  eps_fst.AddArc(0, Arc(0, 0, Weight::One(), 1));
  ArcSort(&eps_fst, OLabelCompare<Arc>());

  TestRhoMatcher no_rho_matcher(eps_fst, MATCH_OUTPUT, kNoLabel);
  EXPECT_EQ(no_rho_matcher.Priority(0), 1);
  no_rho_matcher.SetState(0);
  EXPECT_FALSE(no_rho_matcher.Find(2));

  VectorFst<Arc> sym_fst;
  sym_fst.AddStates(2);
  sym_fst.SetStart(0);
  sym_fst.SetFinal(1, Weight::One());
  sym_fst.AddArc(0, Arc(2, 2, Weight::One(), 1));
  ArcSort(&sym_fst, ILabelCompare<Arc>());

  ComposeFst<Arc> cfst4(
      eps_fst, sym_fst,
      ComposeFstOptions<Arc, TestRhoMatcher>(
          CacheOptions(), new TestRhoMatcher(eps_fst, MATCH_OUTPUT, kNoLabel),
          new TestRhoMatcher(sym_fst, MATCH_INPUT, kSpecialLabel)));
  ASSERT_TRUE(Verify(cfst4));
  EXPECT_TRUE(Equal(ComposeFst<Arc>(eps_fst, sym_fst), cfst4));
}

TEST_F(MatcherTest, ComposeWithPhiMatcher) {
  ComposeFst<Arc> cfst(
      *mfst1_, *mfst2_,
      ComposeFstOptions<Arc, TestPhiMatcher>(
          CacheOptions(), new TestPhiMatcher(*mfst1_, MATCH_NONE, kNoLabel),
          new TestPhiMatcher(*mfst2_, MATCH_INPUT, kSpecialLabel)));
  ASSERT_TRUE(Verify(cfst));
  ASSERT_TRUE(Equal(*mfst4_, cfst));

  ComposeFst<Arc> cfst2(
      *mfst10_, *mfst11_,
      ComposeFstOptions<Arc, TestPhiMatcher>(
          CacheOptions(),
          new TestPhiMatcher(*mfst10_, MATCH_OUTPUT, kSpecialLabel),
          new TestPhiMatcher(*mfst11_, MATCH_INPUT, kSpecialLabel)));
  ASSERT_TRUE(Verify(cfst2));
  ASSERT_TRUE(Equal(*mfst13_, cfst2));
}

TEST_F(MatcherTest, ComposeWithSigmaMatcher) {
  ComposeFst<Arc> cfst(
      *mfst1_, *mfst2_,
      ComposeFstOptions<Arc, TestSigmaMatcher>(
          CacheOptions(), new TestSigmaMatcher(*mfst1_, MATCH_NONE, kNoLabel),
          new TestSigmaMatcher(*mfst2_, MATCH_INPUT, kSpecialLabel)));
  ASSERT_TRUE(Verify(cfst));
  ASSERT_TRUE(Equal(*mfst5_, cfst));

  ComposeFst<Arc> cfst2(
      *mfst10_, *mfst11_,
      ComposeFstOptions<Arc, TestSigmaMatcher>(
          CacheOptions(),
          new TestSigmaMatcher(*mfst10_, MATCH_OUTPUT, kSpecialLabel),
          new TestSigmaMatcher(*mfst11_, MATCH_INPUT, kSpecialLabel)));
  ASSERT_TRUE(Verify(cfst2));
  ASSERT_TRUE(Equal(*mfst14_, cfst2));
}

TEST_F(MatcherTest, ComposeWithLanguageModel) {
  for (auto i = 0; i < 2; ++i) {
    Label phi_label = i == 0 ? 0 : kSpecialLabel;
    if (i == 1) {
      // Relabeled back-off transitions with kSpecialLabel.
      std::vector<std::pair<Label, Label>> relabel;
      relabel.push_back(std::make_pair(0, kSpecialLabel));
      Relabel(lm_fst_.get(), relabel, relabel);
    }
    VectorFst<Arc> fst;

    // Composes LM with string "a".
    fst = ComposeFst<Arc>(
        *lm_fst_, *a_fst_,
        ComposeFstOptions<Arc, TestPhiMatcher>(
            CacheOptions(),
            new TestPhiMatcher(*lm_fst_, MATCH_OUTPUT, phi_label),
            new TestPhiMatcher(*a_fst_, MATCH_NONE, kNoLabel)));
    ASSERT_TRUE(Verify(fst));
    EXPECT_TRUE(Equal(fst, *lm_a_fst_));

    fst = ComposeFst<Arc>(
        *a_fst_, *lm_fst_,
        ComposeFstOptions<Arc, TestPhiMatcher>(
            CacheOptions(), new TestPhiMatcher(*a_fst_, MATCH_NONE, kNoLabel),
            new TestPhiMatcher(*lm_fst_, MATCH_INPUT, phi_label)));
    ASSERT_TRUE(Verify(fst));
    EXPECT_TRUE(Equal(fst, *lm_a_fst_));

    // Composes LM with string "bb".
    fst = ComposeFst<Arc>(
        *lm_fst_, *bb_fst_,
        ComposeFstOptions<Arc, TestPhiMatcher>(
            CacheOptions(),
            new TestPhiMatcher(*lm_fst_, MATCH_OUTPUT, phi_label),
            new TestPhiMatcher(*bb_fst_, MATCH_NONE, kNoLabel)));
    ASSERT_TRUE(Verify(fst));
    EXPECT_TRUE(Equal(fst, *lm_bb_fst_));

    fst = ComposeFst<Arc>(
        *bb_fst_, *lm_fst_,
        ComposeFstOptions<Arc, TestPhiMatcher>(
            CacheOptions(), new TestPhiMatcher(*bb_fst_, MATCH_NONE, kNoLabel),
            new TestPhiMatcher(*lm_fst_, MATCH_INPUT, phi_label)));
    ASSERT_TRUE(Verify(fst));
    EXPECT_TRUE(Equal(fst, *lm_bb_fst_));

    // Checks handling of epsilon transitions:
    // composes LM with string "a" <epsilon> "bb".
    fst = ComposeFst<Arc>(
        *lm_fst_, *a_bb_fst_,
        ComposeFstOptions<Arc, TestPhiMatcher>(
            CacheOptions(),
            new TestPhiMatcher(*lm_fst_, MATCH_OUTPUT, phi_label),
            new TestPhiMatcher(*a_bb_fst_, MATCH_NONE, kNoLabel)));
    fst.Write("/tmp/r.fst");
    ASSERT_TRUE(Verify(fst));
    EXPECT_TRUE(Equal(fst, *lm_a_bb_fst_));

    fst = ComposeFst<Arc>(
        *a_bb_fst_, *lm_fst_,
        ComposeFstOptions<Arc, TestPhiMatcher>(
            CacheOptions(),
            new TestPhiMatcher(*a_bb_fst_, MATCH_NONE, kNoLabel),
            new TestPhiMatcher(*lm_fst_, MATCH_INPUT, phi_label)));
    ASSERT_TRUE(Verify(fst));
    EXPECT_TRUE(Equal(fst, *lm_a_bb_fst_));
  }
}

TEST_F(MatcherTest, ComposeWithMultiEpsMatcher) {
  TestMultiEpsMatcher* m1 = new TestMultiEpsMatcher(*mfst6_, MATCH_NONE);
  TestMultiEpsMatcher* m2 = new TestMultiEpsMatcher(*mfst7_, MATCH_INPUT);
  m2->AddMultiEpsLabel(3);
  m2->AddMultiEpsLabel(4);

  ComposeFst<Arc> cfst(
      *mfst6_, *mfst7_,
      ComposeFstOptions<Arc, TestMultiEpsMatcher, TestMultiEpsFilter>(
          CacheOptions(), m1, m2));
  ASSERT_TRUE(Verify(cfst));
  ASSERT_TRUE(Equal(*mfst8_, cfst));
}

TEST_F(MatcherTest, ComposeWithKeepMultiEpsMatcher) {
  TestMultiEpsMatcher* m1 = new TestMultiEpsMatcher(*mfst6_, MATCH_NONE);
  TestMultiEpsMatcher* m2 = new TestMultiEpsMatcher(*mfst7_, MATCH_INPUT);
  TestMultiEpsFilter* filt =
      new TestMultiEpsFilter(*mfst6_, *mfst7_, m1, m2, true);
  m2->AddMultiEpsLabel(3);
  m2->AddMultiEpsLabel(4);

  ComposeFst<Arc> cfst(
      *mfst6_, *mfst7_,
      ComposeFstOptions<Arc, TestMultiEpsMatcher, TestMultiEpsFilter>(
          CacheOptions(), m1, m2, filt));
  ASSERT_TRUE(Verify(cfst));
  ASSERT_TRUE(Equal(*mfst9_, cfst));
}

TEST_F(MatcherTest, PhiMatcherFinal) {
  TestPhiMatcher matcher1(*lm_fst_, MATCH_INPUT, 0);
  for (Arc::StateId s = 0; s < lm_fst_->NumStates(); ++s) {
    EXPECT_EQ(matcher1.Final(s), lm_fst_->Final(s));
  }

  StdVectorFst fst(*lm_fst_);
  fst.SetFinal(1, Weight(1.0));
  TestPhiMatcher matcher2(fst, MATCH_INPUT, 0);
  EXPECT_EQ(matcher2.Final(0), Weight(1.231511846));
  EXPECT_EQ(matcher2.Final(1), Weight(1.0));
  EXPECT_EQ(matcher2.Final(2), Weight(5.85650349));
  EXPECT_EQ(matcher2.Final(3), Weight(1.356674969));
  EXPECT_EQ(matcher2.Final(4), Weight::One());

  fst.SetFinal(1, Arc::Weight::Zero());
  fst.AddArc(1, Arc(0, 0, Weight(0.5), 1));
  ArcSort(&fst, StdILabelCompare());
  TestPhiMatcher matcher3(fst, MATCH_INPUT, 0);
  for (auto s = 0; s < lm_fst_->NumStates(); ++s) {
    EXPECT_EQ(matcher3.Final(s), lm_fst_->Final(s));
  }
}

TEST_F(MatcherTest, PhiMatcherCycle) {
  absl::SetFlag(&FLAGS_fst_error_fatal, false);

  // States 0 and 1 form a 2-state phi cycle (0 -phi-> 1 -phi-> 0); state 1
  // also has a matching transition on label 1 to final state 2.
  StdVectorFst cyclic_fst;
  const auto s0 = cyclic_fst.AddState();
  const auto s1 = cyclic_fst.AddState();
  const auto s2 = cyclic_fst.AddState();
  cyclic_fst.SetStart(s0);
  cyclic_fst.AddArc(s0, Arc(kSpecialLabel, kSpecialLabel, Weight(0.5), s1));
  cyclic_fst.AddArc(s1, Arc(kSpecialLabel, kSpecialLabel, Weight(0.25), s0));
  cyclic_fst.AddArc(s1, Arc(1, 1, Weight(1.0), s2));
  cyclic_fst.SetFinal(s2, Weight::One());
  ArcSort(&cyclic_fst, StdILabelCompare());

  // Matching label 1 from state 0 succeeds after one phi step without hitting
  // the cycle.
  {
    TestPhiMatcher matcher(cyclic_fst, MATCH_INPUT, kSpecialLabel);
    matcher.SetState(s0);
    ASSERT_TRUE(matcher.Find(1));
    EXPECT_EQ(matcher.Value().nextstate, s2);
    EXPECT_EQ(matcher.Value().weight, Weight(1.5));
    EXPECT_EQ(matcher.Properties(0) & kError, 0);
  }

  // Searching for an unmatched label (2) detects the 0 -> 1 -> 0 phi cycle,
  // returns false, and sets kError.
  {
    TestPhiMatcher matcher(cyclic_fst, MATCH_INPUT, kSpecialLabel);
    matcher.SetState(s0);
    EXPECT_FALSE(matcher.Find(2));
    EXPECT_EQ(matcher.Properties(0) & kError, kError);
  }

  // Final(s0) when neither s0 nor s1 is final detects the 0 -> 1 -> 0 phi
  // cycle, returns Zero(), and sets kError.
  {
    TestPhiMatcher matcher(cyclic_fst, MATCH_INPUT, kSpecialLabel);
    EXPECT_EQ(matcher.Final(s0), Weight::Zero());
    EXPECT_EQ(matcher.Properties(0) & kError, kError);
  }

  // Composing with an FST that triggers the phi cycle terminates and sets
  // kError on the result.
  {
    StdVectorFst query;
    const auto q0 = query.AddState();
    const auto q1 = query.AddState();
    query.SetStart(q0);
    query.AddArc(q0, Arc(2, 2, Weight::One(), q1));
    query.SetFinal(q1, Weight::One());

    ComposeFst<Arc> cfst(
        query, cyclic_fst,
        ComposeFstOptions<Arc, TestPhiMatcher>(
            CacheOptions(), new TestPhiMatcher(query, MATCH_NONE, kNoLabel),
            new TestPhiMatcher(cyclic_fst, MATCH_INPUT, kSpecialLabel)));
    StdVectorFst composed(cfst);
    EXPECT_TRUE(composed.Properties(kError, false));
  }

  // A phi self-loop with phi_loop=false does not loop forever in Find().
  {
    StdVectorFst self_loop_fst;
    const auto s = self_loop_fst.AddState();
    self_loop_fst.SetStart(s);
    self_loop_fst.AddArc(s, Arc(kSpecialLabel, kSpecialLabel, Weight(0.5), s));
    TestPhiMatcher matcher(self_loop_fst, MATCH_INPUT, kSpecialLabel,
                           /*phi_loop=*/false);
    matcher.SetState(s);
    EXPECT_FALSE(matcher.Find(2));
    EXPECT_EQ(matcher.Properties(0) & kError, 0);
  }
}

TEST_F(MatcherTest, SortedMatcher) {
  SortedMatcher<VectorFst<Arc>> sorted_matcher(*mfst2_, MATCH_INPUT);
  sorted_matcher.SetState(0);

  sorted_matcher.LowerBound(0);
  ASSERT_TRUE(!sorted_matcher.Done());
  ASSERT_EQ(sorted_matcher.Value().ilabel, 1);
  ASSERT_EQ(sorted_matcher.Position(), 0);

  sorted_matcher.LowerBound(1);
  ASSERT_TRUE(!sorted_matcher.Done());
  ASSERT_EQ(sorted_matcher.Value().ilabel, 1);
  ASSERT_EQ(sorted_matcher.Position(), 0);

  sorted_matcher.LowerBound(2);
  ASSERT_TRUE(!sorted_matcher.Done());
  ASSERT_EQ(sorted_matcher.Value().ilabel, 2);
  ASSERT_EQ(sorted_matcher.Position(), 1);

  sorted_matcher.LowerBound(3);
  ASSERT_TRUE(sorted_matcher.Done());
  ASSERT_EQ(sorted_matcher.Position(), 2);

  for (auto s = 0; s < mfst2_->NumStates(); ++s) {
    ASSERT_EQ(sorted_matcher.Final(s), mfst2_->Final(s));
  }
}

TEST_F(MatcherTest, IterativeSortedMatcherTest) {
  IterativeTest<SortedMatcher<VectorFst<Arc>>>(*lm_fst_, /*count=*/2);
}

TEST_F(MatcherTest, HashMatcher) {
  HashMatcher<VectorFst<Arc>> hash_matcher(*mfst5_, MATCH_INPUT);

  hash_matcher.SetState(0);

  // "Searches" for epsilon, which just returns the implicit self-loop.
  ASSERT_TRUE(hash_matcher.Find(0));
  ASSERT_TRUE(!hash_matcher.Done());
  ASSERT_EQ(hash_matcher.Value().ilabel, kNoLabel);
  ASSERT_EQ(hash_matcher.Value().olabel, 0);
  hash_matcher.Next();
  ASSERT_TRUE(hash_matcher.Done());

  // Searches for 1, which is (explicitly) present.
  ASSERT_TRUE(hash_matcher.Find(1));
  ASSERT_TRUE(!hash_matcher.Done());
  ASSERT_EQ(hash_matcher.Value().ilabel, 1);
  hash_matcher.Next();
  ASSERT_TRUE(hash_matcher.Done());

  hash_matcher.SetState(4);

  // Searches for 2, of which there are two.
  ASSERT_TRUE(hash_matcher.Find(2));
  ASSERT_TRUE(!hash_matcher.Done());
  ASSERT_EQ(hash_matcher.Value().ilabel, 2);
  hash_matcher.Next();
  ASSERT_TRUE(!hash_matcher.Done());
  ASSERT_EQ(hash_matcher.Value().ilabel, 2);
  hash_matcher.Next();
  ASSERT_TRUE(hash_matcher.Done());

  for (auto s = 0; s < mfst5_->NumStates(); ++s) {
    ASSERT_EQ(hash_matcher.Final(s), mfst5_->Final(s));
  }
}

TEST_F(MatcherTest, IterativeHashMatcherTest) {
  IterativeTest<HashMatcher<VectorFst<Arc>>>(*lm_fst_, /*count=*/2);
}

TEST_F(MatcherTest, ExplicitMatcher) {
  ExplicitMatcher<SortedMatcher<VectorFst<Arc>>> explicit_matcher(*mfst8_,
                                                                  MATCH_INPUT);
  explicit_matcher.SetState(0);

  ASSERT_FALSE(explicit_matcher.Find(0));
  ASSERT_TRUE(explicit_matcher.Done());

  ASSERT_TRUE(explicit_matcher.Find(1));
  ASSERT_FALSE(explicit_matcher.Done());
  ASSERT_EQ(explicit_matcher.Value().ilabel, 1);
  explicit_matcher.Next();
  ASSERT_TRUE(explicit_matcher.Done());

  explicit_matcher.SetState(1);

  ASSERT_TRUE(explicit_matcher.Find(0));
  ASSERT_FALSE(explicit_matcher.Done());
  ASSERT_EQ(explicit_matcher.Value().ilabel, 0);
  explicit_matcher.Next();
  ASSERT_TRUE(explicit_matcher.Done());

  ASSERT_FALSE(explicit_matcher.Find(1));
  ASSERT_TRUE(explicit_matcher.Done());

  for (auto s = 0; s < mfst8_->NumStates(); ++s) {
    ASSERT_EQ(explicit_matcher.Final(s), mfst8_->Final(s));
  }
}

// Verifies Matcher<MatcherFst> ownership on temporaries, non-owning pointer
// construction, safe/unsafe copies, Flags() masking, and GetFst/Final/Priority.
TEST_F(MatcherTest, MatcherFstMatcher) {
  IterativeTest<Matcher<StdArcLookAheadFst>>(StdArcLookAheadFst(*lm_fst_),
                                             /*count=*/1);

  // Construction from a reference copies the MatcherFst (sharing its impl),
  // pointer construction aliases the caller's, and both safe and unsafe copies
  // own a MatcherFst that outlives the source.
  std::unique_ptr<Matcher<StdArcLookAheadFst>> copied_safe;
  std::unique_ptr<Matcher<StdArcLookAheadFst>> copied_unsafe;
  {
    StdArcLookAheadFst local_fst(*lm_fst_);
    Matcher<StdArcLookAheadFst> ref_matcher(local_fst, MATCH_INPUT);
    EXPECT_NE(&ref_matcher.GetFst(), &local_fst);
    EXPECT_EQ(&ref_matcher.GetFst().GetFst(), &local_fst.GetFst());
    EXPECT_EQ(ref_matcher.Flags(), 0u);
    EXPECT_EQ(ref_matcher.Flags(),
              Matcher<StdFst>(local_fst, MATCH_INPUT).Flags());

    Matcher<StdArcLookAheadFst> ptr_matcher(&local_fst, MATCH_INPUT);
    EXPECT_EQ(&ptr_matcher.GetFst(), &local_fst);

    copied_unsafe.reset(ptr_matcher.Copy(/*safe=*/false));
    EXPECT_NE(&copied_unsafe->GetFst(), &local_fst);
    EXPECT_EQ(&copied_unsafe->GetFst().GetFst(), &local_fst.GetFst());

    copied_safe.reset(ptr_matcher.Copy(/*safe=*/true));
    EXPECT_NE(&copied_safe->GetFst(), &local_fst);
    EXPECT_NE(&copied_safe->GetFst().GetFst(), &local_fst.GetFst());
  }
  IterateAndMatch(copied_unsafe->GetFst(), copied_unsafe.get());
  IterateAndMatch(copied_safe->GetFst(), copied_safe.get());

  // Owning construction from a temporary MatcherFst keeps the FST alive.
  Matcher<StdArcLookAheadFst> temp_matcher(StdArcLookAheadFst(*lm_fst_),
                                           MATCH_INPUT);
  EXPECT_EQ(temp_matcher.GetFst().NumStates(), lm_fst_->NumStates());
  EXPECT_EQ(temp_matcher.Priority(0), lm_fst_->NumArcs(0));
  IterateAndMatch(temp_matcher.GetFst(), &temp_matcher);
}

// Verifies LookAheadMatcher<MatcherFst> ownership on temporaries, non-owning
// pointer construction, safe/unsafe copies, Flags(), GetFst/Final/Priority, and
// typed composition filters.
TEST_F(MatcherTest, MatcherFstLookAheadMatcher) {
  // Construction from a reference copies the MatcherFst (sharing its impl),
  // pointer construction aliases the caller's, and both safe and unsafe copies
  // own a MatcherFst that outlives the source.
  std::unique_ptr<LookAheadMatcher<StdArcLookAheadFst>> copied_safe;
  std::unique_ptr<LookAheadMatcher<StdArcLookAheadFst>> copied_unsafe;
  {
    StdArcLookAheadFst local_fst(*lm_fst_);
    LookAheadMatcher<StdArcLookAheadFst> ref_matcher(local_fst, MATCH_INPUT);
    EXPECT_NE(&ref_matcher.GetFst(), &local_fst);
    EXPECT_EQ(&ref_matcher.GetFst().GetFst(), &local_fst.GetFst());
    EXPECT_NE(ref_matcher.Flags() & kInputLookAheadMatcher, 0u);
    EXPECT_EQ(ref_matcher.Flags(),
              LookAheadMatcher<StdFst>(local_fst, MATCH_INPUT).Flags());

    LookAheadMatcher<StdArcLookAheadFst> ptr_matcher(&local_fst, MATCH_INPUT);
    EXPECT_EQ(&ptr_matcher.GetFst(), &local_fst);

    copied_unsafe.reset(ptr_matcher.Copy(/*safe=*/false));
    EXPECT_NE(&copied_unsafe->GetFst(), &local_fst);
    EXPECT_EQ(&copied_unsafe->GetFst().GetFst(), &local_fst.GetFst());

    copied_safe.reset(ptr_matcher.Copy(/*safe=*/true));
    EXPECT_NE(&copied_safe->GetFst(), &local_fst);
    EXPECT_NE(&copied_safe->GetFst().GetFst(), &local_fst.GetFst());
  }
  IterateAndMatch(copied_unsafe->GetFst(), copied_unsafe.get());
  IterateAndMatch(copied_safe->GetFst(), copied_safe.get());

  // Owning construction from a temporary MatcherFst keeps the FST alive.
  LookAheadMatcher<StdArcLookAheadFst> temp_matcher(
      StdArcLookAheadFst(*lm_fst_), MATCH_INPUT);
  EXPECT_EQ(temp_matcher.GetFst().NumStates(), lm_fst_->NumStates());
  EXPECT_EQ(temp_matcher.Priority(0), lm_fst_->NumArcs(0));
  IterateAndMatch(temp_matcher.GetFst(), &temp_matcher);

  // Typed composition instantiates LookAheadMatcher<MatcherFst> in
  // ComposeFstImpl and LookAheadComposeFilter and runs it through a safe copy.
  StdVectorFst sorted_m1(*mfst1_);
  ArcSort(&sorted_m1, OLabelCompare<Arc>());
  StdArcLookAheadFst la_m1(sorted_m1);
  using M1 = LookAheadMatcher<StdArcLookAheadFst>;
  using M2 = Matcher<StdVectorFst>;
  using BaseFilter = AltSequenceComposeFilter<M1, M2>;
  using Filter = LookAheadComposeFilter<BaseFilter, M1, M2, MATCH_OUTPUT>;
  ComposeFstImplOptions<M1, M2, Filter> opts;
  ComposeFst<Arc> cfst(la_m1, *mfst3_, opts);
  ComposeFst<Arc> cfst_safe(cfst, /*safe=*/true);
  ASSERT_TRUE(Verify(cfst_safe));
  EXPECT_TRUE(Equal(ComposeFst<Arc>(sorted_m1, *mfst3_), cfst_safe));
}

// Verifies StateIterator, ArcIterator, Matcher, and LookAheadMatcher
// specializations match MatcherFst instantiations with a custom Data parameter.
TEST_F(MatcherTest, MatcherFstCustomDataSpecializations) {
  using CustomArcLookAheadFst = MatcherFst<
      ConstFst<Arc>, ArcLookAheadMatcher<SortedMatcher<ConstFst<Arc>>>,
      kCustomDataMatcherFstName, CustomMatcherFstInit, CustomMatcherData>;
  const CustomArcLookAheadFst cfst(*lm_fst_);

  StateId num_states = 0;
  for (StateIterator<CustomArcLookAheadFst> siter(cfst); !siter.Done();
       siter.Next()) {
    ++num_states;
    size_t num_arcs = 0;
    for (ArcIterator<CustomArcLookAheadFst> aiter(cfst, siter.Value());
         !aiter.Done(); aiter.Next()) {
      ++num_arcs;
    }
    EXPECT_EQ(num_arcs, cfst.NumArcs(siter.Value()));
  }
  EXPECT_EQ(num_states, cfst.NumStates());

  Matcher<CustomArcLookAheadFst> matcher(cfst, MATCH_INPUT);
  EXPECT_EQ(matcher.GetFst().NumStates(), cfst.NumStates());
  EXPECT_EQ(matcher.Flags(), 0u);
  IterateAndMatch(matcher.GetFst(), &matcher);

  LookAheadMatcher<CustomArcLookAheadFst> lmatcher(cfst, MATCH_INPUT);
  EXPECT_EQ(lmatcher.GetFst().NumStates(), cfst.NumStates());
  EXPECT_NE(lmatcher.Flags() & kInputLookAheadMatcher, 0u);
  IterateAndMatch(lmatcher.GetFst(), &lmatcher);
}

// Wraps an FST to count `NumArcs(StateId)` calls and optionally force
// `InitArcIterator` through an `ArcIteratorBase` fallback.
class CountingNumArcsFst : public StdFst {
 public:
  CountingNumArcsFst(const StdFst& fst, bool use_base_iterator)
      : fst_(fst), use_base_iterator_(use_base_iterator) {}

  StateId Start() const override { return fst_.Start(); }
  Weight Final(StateId s) const override { return fst_.Final(s); }
  size_t NumArcs(StateId s) const override {
    ++num_arcs_calls_;
    return fst_.NumArcs(s);
  }
  size_t NumInputEpsilons(StateId s) const override {
    return fst_.NumInputEpsilons(s);
  }
  size_t NumOutputEpsilons(StateId s) const override {
    return fst_.NumOutputEpsilons(s);
  }
  uint64_t Properties(uint64_t mask, bool test) const override {
    return fst_.Properties(mask, test);
  }
  const std::string& Type() const override { return fst_.Type(); }
  CountingNumArcsFst* Copy(bool safe = false) const override {
    return new CountingNumArcsFst(fst_, use_base_iterator_);
  }
  const SymbolTable* InputSymbols() const override {
    return fst_.InputSymbols();
  }
  const SymbolTable* OutputSymbols() const override {
    return fst_.OutputSymbols();
  }
  void InitStateIterator(StateIteratorData<Arc>* data) const override {
    fst_.InitStateIterator(data);
  }
  void InitArcIterator(StateId s, ArcIteratorData<Arc>* data) const override {
    if (!use_base_iterator_) {
      fst_.InitArcIterator(s, data);
      return;
    }
    class DelegatingArcIteratorBase : public ArcIteratorBase<Arc> {
     public:
      DelegatingArcIteratorBase(const StdFst& fst, StateId state)
          : aiter_(fst, state) {}
      bool Done() const override { return aiter_.Done(); }
      const Arc& Value() const override { return aiter_.Value(); }
      void Next() override { aiter_.Next(); }
      size_t Position() const override { return aiter_.Position(); }
      void Reset() override { aiter_.Reset(); }
      void Seek(size_t a) override { aiter_.Seek(a); }
      uint8_t Flags() const override { return aiter_.Flags(); }
      void SetFlags(uint8_t flags, uint8_t mask) override {
        aiter_.SetFlags(flags, mask);
      }

     private:
      ArcIterator<StdFst> aiter_;
    };
    data->base = std::make_unique<DelegatingArcIteratorBase>(fst_, s);
  }

  size_t num_arcs_calls() const { return num_arcs_calls_; }

 private:
  const StdFst& fst_;
  bool use_base_iterator_;
  mutable size_t num_arcs_calls_ = 0;
};

TEST_F(MatcherTest, SortedMatcherAvoidsRedundantNumArcsLookup) {
  const StdConstFst cfst(*lm_fst_);
  const StdCompactAcceptorFst compact_fst(*lm_fst_);
  const ArcSortFst<StdArc, ILabelCompare<StdArc>> sorted_fst(
      *lm_fst_, ILabelCompare<Arc>());
  const StdArcLookAheadFst la_fst(*lm_fst_);
  const StateId start = lm_fst_->Start();
  const size_t expected_narcs = lm_fst_->NumArcs(start);
  EXPECT_EQ(
      arc_iterator_internal::TryNumArcs(ArcIterator<StdConstFst>(cfst, start)),
      expected_narcs);
  EXPECT_EQ(arc_iterator_internal::TryNumArcs(
                ArcIterator<StdVectorFst>(*lm_fst_, start)),
            expected_narcs);
  EXPECT_EQ(arc_iterator_internal::TryNumArcs(
                ArcIterator<StdCompactAcceptorFst>(compact_fst, start)),
            expected_narcs);
  EXPECT_EQ(arc_iterator_internal::TryNumArcs(
                ArcIterator<ArcSortFst<StdArc, ILabelCompare<StdArc>>>(
                    sorted_fst, start)),
            expected_narcs);
  EXPECT_EQ(arc_iterator_internal::TryNumArcs(
                ArcIterator<StdArcLookAheadFst>(la_fst, start)),
            expected_narcs);
  IterativeTest<SortedMatcher<StdConstFst>>(cfst, /*count=*/1);
  IterativeTest<SortedMatcher<StdVectorFst>>(*lm_fst_, /*count=*/1);
  IterativeTest<SortedMatcher<StdCompactAcceptorFst>>(compact_fst, /*count=*/1);
  IterativeTest<SortedMatcher<ArcSortFst<StdArc, ILabelCompare<StdArc>>>>(
      sorted_fst, /*count=*/1);

  // Generic `StdFst` backed by contiguous `ArcIteratorData::arcs` should not
  // call `NumArcs(s)` during `SortedMatcher::SetState`.
  const CountingNumArcsFst direct_fst(cfst, /*use_base_iterator=*/false);
  EXPECT_EQ(
      arc_iterator_internal::TryNumArcs(ArcIterator<StdFst>(direct_fst, start)),
      expected_narcs);
  SortedMatcher<StdFst> direct_matcher(&direct_fst, MATCH_INPUT);
  IterateAndMatch(direct_fst, &direct_matcher);
  EXPECT_EQ(direct_fst.num_arcs_calls(), 0u);

  // Generic `StdFst` backed by an `ArcIteratorBase` falls back to `NumArcs(s)`.
  const CountingNumArcsFst base_fst(cfst, /*use_base_iterator=*/true);
  EXPECT_EQ(
      arc_iterator_internal::TryNumArcs(ArcIterator<StdFst>(base_fst, start)),
      std::nullopt);
  SortedMatcher<StdFst> base_matcher(&base_fst, MATCH_INPUT);
  IterateAndMatch(base_fst, &base_matcher);
  EXPECT_GT(base_fst.num_arcs_calls(), 0u);
}

TEST_F(MatcherTest, SortedMatcherSpanBinarySearch) {
  static_assert(
      !std::is_same_v<decltype(arc_iterator_internal::TryArcSpan(
                          std::declval<const ArcIterator<StdConstFst>&>())),
                      std::nullopt_t>);
  static_assert(
      !std::is_same_v<decltype(arc_iterator_internal::TryArcSpan(
                          std::declval<const ArcIterator<StdVectorFst>&>())),
                      std::nullopt_t>);
  static_assert(
      !std::is_same_v<decltype(arc_iterator_internal::TryArcSpan(
                          std::declval<const ArcIterator<
                              ArcSortFst<StdArc, ILabelCompare<StdArc>>>&>())),
                      std::nullopt_t>);
  static_assert(!std::is_same_v<
                decltype(arc_iterator_internal::TryArcSpan(
                    std::declval<const ArcIterator<StdArcLookAheadFst>&>())),
                std::nullopt_t>);
  static_assert(std::is_same_v<
                decltype(arc_iterator_internal::TryArcSpan(
                    std::declval<const ArcIterator<StdCompactAcceptorFst>&>())),
                std::nullopt_t>);
  static_assert(
      !std::is_same_v<decltype(arc_iterator_internal::TryArcSpan(
                          std::declval<const ArcIterator<StdFst>&>())),
                      std::nullopt_t>);

  // Build an acceptor with an empty state (0), a single-arc state (1), and a
  // multi-arc state with duplicate labels (2: labels 2, 5, 5, 5, 9).
  StdVectorFst vfst;
  vfst.AddStates(3);
  vfst.SetStart(0);
  vfst.AddArc(1, Arc(4, 4, Weight(1.0f), 0));
  vfst.AddArc(2, Arc(2, 2, Weight(1.0f), 0));
  vfst.AddArc(2, Arc(5, 5, Weight(2.0f), 0));
  vfst.AddArc(2, Arc(5, 5, Weight(3.0f), 1));
  vfst.AddArc(2, Arc(5, 5, Weight(4.0f), 2));
  vfst.AddArc(2, Arc(9, 9, Weight(5.0f), 0));
  ArcSort(&vfst, ILabelCompare<Arc>());

  const auto check_matcher = [](auto* matcher, MatchType match_type) {
    // Empty state.
    matcher->SetState(0);
    EXPECT_FALSE(matcher->Find(2));
    EXPECT_TRUE(matcher->Done());
    matcher->LowerBound(2);
    EXPECT_TRUE(matcher->Done());
    EXPECT_EQ(matcher->Position(), 0u);

    // Single-arc state (label 4).
    matcher->SetState(1);
    EXPECT_FALSE(matcher->Find(3));
    EXPECT_TRUE(matcher->Done());
    EXPECT_TRUE(matcher->Find(4));
    ASSERT_FALSE(matcher->Done());
    EXPECT_EQ(matcher->Position(), 0u);
    EXPECT_EQ(match_type == MATCH_INPUT ? matcher->Value().ilabel
                                        : matcher->Value().olabel,
              4);
    matcher->Next();
    EXPECT_TRUE(matcher->Done());
    EXPECT_FALSE(matcher->Find(5));
    EXPECT_TRUE(matcher->Done());
    matcher->LowerBound(3);
    EXPECT_FALSE(matcher->Done());
    EXPECT_EQ(matcher->Position(), 0u);
    matcher->LowerBound(5);
    EXPECT_TRUE(matcher->Done());
    EXPECT_EQ(matcher->Position(), 1u);

    // Multi-arc state with duplicates (labels 2, 5, 5, 5, 9).
    matcher->SetState(2);
    EXPECT_FALSE(matcher->Find(1));
    EXPECT_FALSE(matcher->Find(4));
    EXPECT_FALSE(matcher->Find(6));
    EXPECT_FALSE(matcher->Find(10));

    EXPECT_TRUE(matcher->Find(5));
    EXPECT_EQ(matcher->Position(), 1u);
    std::vector<float> matched_weights;
    for (; !matcher->Done(); matcher->Next()) {
      EXPECT_EQ(match_type == MATCH_INPUT ? matcher->Value().ilabel
                                          : matcher->Value().olabel,
                5);
      matched_weights.push_back(matcher->Value().weight.Value());
    }
    EXPECT_EQ(matched_weights, (std::vector<float>{2.0f, 3.0f, 4.0f}));

    matcher->LowerBound(1);
    EXPECT_EQ(matcher->Position(), 0u);
    EXPECT_FALSE(matcher->Done());
    matcher->LowerBound(5);
    EXPECT_EQ(matcher->Position(), 1u);
    EXPECT_FALSE(matcher->Done());
    matcher->LowerBound(6);
    EXPECT_EQ(matcher->Position(), 4u);
    ASSERT_FALSE(matcher->Done());
    EXPECT_EQ(match_type == MATCH_INPUT ? matcher->Value().ilabel
                                        : matcher->Value().olabel,
              9);
    matcher->LowerBound(10);
    EXPECT_EQ(matcher->Position(), 5u);
    EXPECT_TRUE(matcher->Done());
  };

  const StdConstFst cfst(vfst);
  const StdCompactAcceptorFst compact_fst(vfst);
  const ArcSortFst<StdArc, ILabelCompare<StdArc>> sorted_fst(
      vfst, ILabelCompare<Arc>());
  const StdArcLookAheadFst la_fst(vfst);
  const CountingNumArcsFst direct_fst(cfst, /*use_base_iterator=*/false);
  const CountingNumArcsFst base_fst(cfst, /*use_base_iterator=*/true);

  for (const MatchType match_type : {MATCH_INPUT, MATCH_OUTPUT}) {
    SortedMatcher<StdVectorFst> vm(vfst, match_type);
    check_matcher(&vm, match_type);

    SortedMatcher<StdConstFst> cm(cfst, match_type);
    check_matcher(&cm, match_type);

    SortedMatcher<StdCompactAcceptorFst> cpm(compact_fst, match_type);
    check_matcher(&cpm, match_type);

    SortedMatcher<ArcSortFst<StdArc, ILabelCompare<StdArc>>> sm(sorted_fst,
                                                                match_type);
    check_matcher(&sm, match_type);

    SortedMatcher<StdArcLookAheadFst> lam(la_fst, match_type);
    check_matcher(&lam, match_type);

    SortedMatcher<StdFst> dm(&direct_fst, match_type);
    check_matcher(&dm, match_type);

    SortedMatcher<StdFst> bm(&base_fst, match_type);
    check_matcher(&bm, match_type);
  }
  EXPECT_EQ(direct_fst.num_arcs_calls(), 0u);

  // Verify `MATCH_OUTPUT` searches by `olabel` (distinct from `ilabel`).
  StdVectorFst transducer;
  transducer.AddStates(2);
  transducer.SetStart(0);
  transducer.AddArc(0, Arc(30, 2, Weight(1.0f), 1));
  transducer.AddArc(0, Arc(20, 5, Weight(2.0f), 1));
  transducer.AddArc(0, Arc(10, 5, Weight(3.0f), 1));
  ArcSort(&transducer, OLabelCompare<Arc>());
  const StdConstFst const_transducer(transducer);
  SortedMatcher<StdConstFst> om(const_transducer, MATCH_OUTPUT);
  om.SetState(0);
  EXPECT_FALSE(om.Find(20));
  EXPECT_TRUE(om.Find(5));
  EXPECT_EQ(om.Position(), 1u);
  EXPECT_EQ(om.Value().ilabel, 10);
  om.Next();
  ASSERT_FALSE(om.Done());
  EXPECT_EQ(om.Value().ilabel, 20);
  om.Next();
  EXPECT_TRUE(om.Done());
}

}  // namespace
}  // namespace fst
