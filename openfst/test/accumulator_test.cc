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
// Unit test for the Accumulator classes.

#include "openfst/lib/accumulator.h"

#include <cstddef>
#include <memory>
#include <utility>
#include <vector>

#include "openfst/compat/file_path.h"
#include "gtest/gtest.h"
#include "absl/base/options.h"
#include "absl/types/span.h"
#include "openfst/lib/arc-map.h"
#include "openfst/lib/arc.h"
#include "openfst/lib/float-weight.h"
#include "openfst/lib/fst.h"
#include "openfst/lib/replace.h"
#include "openfst/lib/vector-fst.h"

namespace fst {
namespace {

using Arc = StdArc;
using Label = Arc::Label;
using StateId = Arc::StateId;
using Weight = Arc::Weight;

template <class A, class A1, class A2>
void TestAccumulator(const Fst<A>& fst, A1* accum1, A2* accum2) {
  using W = typename A::Weight;
  for (StateIterator<Fst<A>> siter(fst); !siter.Done(); siter.Next()) {
    const StateId s = siter.Value();
    accum1->SetState(s);
    accum2->SetState(s);
    ArcIterator<Fst<A>> aiter(fst, s);
    const size_t narcs = fst.NumArcs(s);
    const size_t mid = narcs / 2;
    W w1 = accum1->Sum(W::Zero(), &aiter, 0, mid);
    W w2 = accum2->Sum(W::Zero(), &aiter, 0, mid);
    EXPECT_TRUE(ApproxEqual(w1, w2))
        << s << ": " << w1.Value() << " " << w2.Value();
    w1 = accum1->Sum(W::Zero(), &aiter, mid, narcs);
    w2 = accum2->Sum(W::Zero(), &aiter, mid, narcs);
    EXPECT_TRUE(ApproxEqual(w1, w2))
        << s << ": " << w1.Value() << " " << w2.Value();
    w1 = accum1->Sum(W::Zero(), &aiter, 0, narcs);
    w2 = accum2->Sum(W::Zero(), &aiter, 0, narcs);
    EXPECT_TRUE(ApproxEqual(w1, w2))
        << s << ": " << w1.Value() << " " << w2.Value();
  }
}

class AccumulatorTest : public testing::Test {
 protected:
  void SetUp() override {
    fst_.reset(VectorFst<Arc>::Read(JoinPath(
        std::string("."),
        "openfst/test/testdata/accumulator/ac.fst")));
  }

  std::unique_ptr<const VectorFst<Arc>> fst_;
};

TEST_F(AccumulatorTest, LogAccumulatorTest) {
  using LArc = Log64Arc;
  auto accum = std::make_unique<LogAccumulator<LArc>>();
  VectorFst<LArc> lfst;
  ArcMap(*fst_, &lfst, WeightConvertMapper<Arc, LArc>());
  accum->Init(lfst);
  auto ref_accum = std::make_unique<DefaultAccumulator<LArc>>();
  TestAccumulator(lfst, accum.get(), ref_accum.get());

  LogAccumulator<LArc> copy_accum(*accum);
  DefaultAccumulator<LArc> copy_ref_accum(*ref_accum);
  accum = nullptr;
  ref_accum = nullptr;

  TestAccumulator(lfst, &copy_accum, &copy_ref_accum);
}

TEST_F(AccumulatorTest, FastLogAccumulatorTest) {
  auto accum = std::make_unique<FastLogAccumulator<Arc>>();
  accum->Init(*fst_);
  auto ref_accum = std::make_unique<LogAccumulator<Arc>>();
  TestAccumulator(*fst_, accum.get(), ref_accum.get());

  FastLogAccumulator<Arc> copy_accum(*accum);
  LogAccumulator<Arc> copy_ref_accum(*ref_accum);
  accum = nullptr;
  ref_accum = nullptr;

  TestAccumulator(*fst_, &copy_accum, &copy_ref_accum);
}

TEST_F(AccumulatorTest, FastLogAccumulatorDataSpans) {
  FastLogAccumulator<Arc> accum;
  accum.Init(*fst_);
  std::shared_ptr<FastLogAccumulatorData> data = accum.GetData();
  ASSERT_NE(data, nullptr);
  EXPECT_FALSE(data->Weights().empty());
  EXPECT_FALSE(data->WeightPositions().empty());
  for (const int pos : data->WeightPositions()) {
    EXPECT_GE(pos, -1);
    if (pos >= 0) {
      EXPECT_LT(static_cast<size_t>(pos), data->Weights().size());
    }
  }
  // States past WeightPositions().size() are valid and fall back cleanly.
  const StateId high_state =
      static_cast<StateId>(data->WeightPositions().size());
  accum.SetState(high_state);
}

#if defined(GTEST_HAS_DEATH_TEST) &&                  \
    (!defined(NDEBUG) || ABSL_OPTION_HARDENED == 1 || \
     ABSL_OPTION_HARDENED == 2)
class CorruptFastLogAccumulatorData : public FastLogAccumulatorData {
 public:
  CorruptFastLogAccumulatorData(std::vector<double> weights,
                                std::vector<int> positions)
      : FastLogAccumulatorData(/*arc_limit=*/20, /*arc_period=*/10),
        weights_(std::move(weights)),
        positions_(std::move(positions)) {
    Init(weights_, positions_);
  }

  bool IsMutable() const override { return false; }

  void SetData(std::vector<double>* weights,
               std::vector<int>* weight_positions) override {}

 private:
  std::vector<double> weights_;
  std::vector<int> positions_;
};

using AccumulatorDeathTest = AccumulatorTest;

TEST_F(AccumulatorDeathTest, FastLogAccumulatorSetStateRejectsNegativeState) {
  FastLogAccumulator<Arc> accum;
  accum.Init(*fst_);
  EXPECT_DEATH(accum.SetState(kNoStateId), "");
  EXPECT_DEATH(accum.SetState(-1'073'741'822), "");
}

TEST_F(AccumulatorDeathTest, FastLogAccumulatorSetStateRejectsCorruptPosition) {
  auto oob_pos_data = std::make_shared<CorruptFastLogAccumulatorData>(
      std::vector<double>{1.0}, std::vector<int>{1});
  FastLogAccumulator<Arc> oob_accum(oob_pos_data);
  EXPECT_DEATH(oob_accum.SetState(0), "");

  auto neg_pos_data = std::make_shared<CorruptFastLogAccumulatorData>(
      std::vector<double>{1.0}, std::vector<int>{-2});
  FastLogAccumulator<Arc> neg_accum(neg_pos_data);
  EXPECT_DEATH(neg_accum.SetState(0), "");
}

TEST_F(AccumulatorDeathTest, FastLogAccumulatorSumRejectsOutOfBoundsIndex) {
  auto short_data = std::make_shared<CorruptFastLogAccumulatorData>(
      std::vector<double>{1.0}, std::vector<int>{0});
  FastLogAccumulator<Arc> accum(short_data);
  accum.SetState(0);
  ArcIterator<VectorFst<Arc>> aiter(*fst_, fst_->Start());
  // arc_period=10, begin=0, end=10 -> index_begin=0, index_end=1 (>= size 1).
  EXPECT_DEATH((void)accum.Sum(Weight::Zero(), &aiter, 0, 10), "");
}

TEST_F(AccumulatorDeathTest, CacheLogAccumulatorRejectsInvalidStateAndBounds) {
  // Use arc_limit=0 so caching is active on the start state.
  CacheLogAccumulator<Arc> accum(/*arc_limit=*/0);
  accum.Init(*fst_);
  EXPECT_DEATH(accum.SetState(kNoStateId), "");

  const StateId s = fst_->Start();
  const size_t narcs = fst_->NumArcs(s);
  accum.SetState(s);
  ArcIterator<VectorFst<Arc>> aiter(*fst_, s);

  EXPECT_DEATH((void)accum.Sum(Weight::Zero(), &aiter, -1, 0), "");
  EXPECT_DEATH((void)accum.Sum(Weight::Zero(), &aiter, 1, 0), "");
  EXPECT_DEATH((void)accum.Sum(Weight::Zero(), &aiter, 0, -1), "");
  EXPECT_DEATH((void)accum.Sum(Weight::Zero(), &aiter, 0,
                               static_cast<ssize_t>(narcs + 1)),
               "");

  // LowerBound at pos == narcs (Done) is valid, while pos > narcs traps.
  aiter.Seek(narcs);
  EXPECT_EQ(accum.LowerBound(Weight::One(), &aiter), narcs);
  aiter.Seek(narcs + 1);
  EXPECT_DEATH((void)accum.LowerBound(Weight::One(), &aiter), "");

  // Uncached path (cache disabled / arc_limit > narcs) also rejects end > narcs
  // and works safely before SetState (weights_ initialized to nullptr).
  CacheLogAccumulator<Arc> uncached(static_cast<ssize_t>(narcs + 1));
  uncached.Init(*fst_);
  aiter.Reset();
  EXPECT_EQ(uncached.Sum(Weight::Zero(), &aiter, 0, 0), Weight::Zero());
  uncached.SetState(s);
  EXPECT_DEATH((void)uncached.Sum(Weight::Zero(), &aiter, 0,
                                  static_cast<ssize_t>(narcs + 1)),
               "");

  // Negative arc_limit caches all states rather than wrapping to SIZE_MAX.
  CacheLogAccumulator<Arc> neg_limit(/*arc_limit=*/-1);
  neg_limit.Init(*fst_);
  neg_limit.SetState(s);
  aiter.Reset();
  EXPECT_DEATH((void)neg_limit.Sum(Weight::Zero(), &aiter, 0,
                                   static_cast<ssize_t>(narcs + 1)),
               "");
}
#endif

class ImmutableFastLogAccumulatorData : public FastLogAccumulatorData {
 public:
  ImmutableFastLogAccumulatorData() : FastLogAccumulatorData(20, 20) {}
  bool IsMutable() const override { return false; }
  void SetData(std::vector<double>* weights,
               std::vector<int>* weight_positions) override {}
};

VectorFst<Arc> SetWeightsToInfinity(const VectorFst<Arc>& fst) {
  VectorFst<Arc> inf_fst(fst);
  fst::TimesMapper<Arc> mapper(Arc::Weight::Zero());
  fst::ArcMap(&inf_fst, &mapper);
  return inf_fst;
}

TEST_F(AccumulatorTest, FastLogAccumulatorTestWithInfinity) {
  const auto inf_fst = SetWeightsToInfinity(*fst_);

  std::shared_ptr<FastLogAccumulatorData> immutable_data =
      std::make_shared<ImmutableFastLogAccumulatorData>();
  auto accum = std::make_unique<FastLogAccumulator<Arc>>(immutable_data);
  accum->Init(inf_fst);
  auto ref_accum = std::make_unique<LogAccumulator<Arc>>();
  TestAccumulator(inf_fst, accum.get(), ref_accum.get());

  FastLogAccumulator<Arc> copy_accum(*accum);
  LogAccumulator<Arc> copy_ref_accum(*ref_accum);

  TestAccumulator(inf_fst, &copy_accum, &copy_ref_accum);
}

TEST_F(AccumulatorTest, CacheLogAccumulatorTest) {
  LogAccumulator<Arc> ref_accum;
  // Test with GC disabled
  {
    auto accum = std::make_unique<CacheLogAccumulator<Arc>>();
    accum->Init(*fst_);
    TestAccumulator(*fst_, accum.get(), &ref_accum);

    for (const bool safe : {false, true}) {
      auto copy_accum =
          std::make_unique<CacheLogAccumulator<Arc>>(*accum, safe);
      accum = nullptr;
      TestAccumulator(*fst_, copy_accum.get(), &ref_accum);
      accum = std::move(copy_accum);
    }
  }
  // Test with GC enabled
  {
    auto accum =
        std::make_unique<CacheLogAccumulator<Arc>>(10, true, 4 * 20 * 2);
    accum->Init(*fst_);
    TestAccumulator(*fst_, accum.get(), &ref_accum);

    for (const bool safe : {false, true}) {
      auto copy_accum =
          std::make_unique<CacheLogAccumulator<Arc>>(*accum, safe);
      accum = nullptr;
      TestAccumulator(*fst_, copy_accum.get(), &ref_accum);
      accum = std::move(copy_accum);
    }
  }
}

TEST_F(AccumulatorTest, ReplaceAccumulatorTest) {
  VectorFst<Arc> root_fst;
  root_fst.SetStart(root_fst.AddState());
  Arc arc(0, -2, Weight::One(), root_fst.AddState());
  root_fst.AddArc(root_fst.Start(), arc);
  root_fst.SetFinal(arc.nextstate, Weight::One());
  std::vector<std::pair<Label, const Fst<Arc>*>> fst_tuples;
  fst_tuples.push_back(std::make_pair(-1, &root_fst));
  fst_tuples.push_back(std::make_pair(-2, fst_.get()));
  auto state_table =
      std::make_unique<DefaultReplaceStateTable<Arc>>(fst_tuples, -1);
  auto accum = std::make_unique<ReplaceAccumulator<FastLogAccumulator<Arc>>>();
  accum->Init(fst_tuples, state_table.get());
  ReplaceFstOptions<Arc> opts;
  opts.root = -1;
  opts.state_table = state_table.release();
  ReplaceFst<Arc> replace(fst_tuples, opts);
  LogAccumulator<Arc> ref_accum;
  TestAccumulator(replace, accum.get(), &ref_accum);

  ReplaceAccumulator<FastLogAccumulator<Arc>> copy_accum(*accum);
  accum = nullptr;
  TestAccumulator(replace, &copy_accum, &ref_accum);
}

}  // namespace
}  // namespace fst
