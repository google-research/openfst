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
// Unit test for Prune.

#include "openfst/lib/prune.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <istream>
#include <memory>
#include <ostream>
#include <string>
#include <utility>
#include <vector>

#include "openfst/compat/file_path.h"
#include "gmock/gmock.h"
#include "gtest/gtest.h"
#include "absl/base/no_destructor.h"
#include "absl/flags/flag.h"
#include "absl/flags/reflection.h"
#include "openfst/lib/arc.h"
#include "openfst/lib/arcfilter.h"
#include "openfst/lib/equal.h"
#include "openfst/lib/fst.h"
#include "openfst/lib/properties.h"
#include "openfst/lib/shortest-distance.h"
#include "openfst/lib/util.h"
#include "openfst/lib/vector-fst.h"
#include "openfst/lib/verify.h"
#include "openfst/lib/weight.h"
#include "openfst/script/equal.h"
#include "openfst/script/fst-class.h"
#include "openfst/script/prune.h"
#include "openfst/script/weight-class.h"

namespace fst {
namespace {

using Arc = StdArc;
using Weight = Arc::Weight;

class PruneTest : public testing::Test {
 protected:
  void SetUp() override {
    const std::string path = JoinPath(
        std::string("."), "openfst/test/testdata/prune");
    const std::string prune1_name = JoinPath(path, "p1.fst");
    const std::string prune2_name = JoinPath(path, "p2.fst");

    pfst1_.reset(VectorFst<Arc>::Read(prune1_name));
    // pfst2_ = Prune(pfst1_)
    pfst2_.reset(VectorFst<Arc>::Read(prune2_name));
  }

  std::unique_ptr<const VectorFst<Arc>> pfst1_;
  std::unique_ptr<const VectorFst<Arc>> pfst2_;
};

TEST_F(PruneTest, DestructivePrune) {
  VectorFst<Arc> nfst;

  VectorFst<Arc> vfst(*pfst1_);

  Prune(&vfst, Weight(0.5));
  ASSERT_TRUE(Verify(vfst));
  ASSERT_TRUE(Equal(*pfst2_, vfst));

  Prune(&vfst, Weight(-1.0));
  ASSERT_TRUE(Verify(vfst));
  ASSERT_TRUE(Equal(nfst, vfst));

  Prune(&nfst, Weight(0.5));
  ASSERT_TRUE(Verify(vfst));

  Prune(&nfst, Weight(-1.0));
  ASSERT_TRUE(Verify(vfst));

  vfst = *pfst1_;
  Prune(&vfst, Weight::One());
  ASSERT_TRUE(Verify(vfst));
  ASSERT_TRUE(Equal(*pfst2_, vfst));

  vfst = *pfst1_;
  Prune(&vfst, Weight::Zero());
  ASSERT_TRUE(Verify(vfst));
  ASSERT_TRUE(Equal(*pfst1_, vfst));

  Prune(&vfst, Weight::Zero(), vfst.NumStates());
  ASSERT_TRUE(Verify(vfst));
  ASSERT_TRUE(Equal(*pfst1_, vfst));

  Prune(&vfst, Weight::Zero(), 3);
  ASSERT_TRUE(Verify(vfst));
  ASSERT_EQ(vfst.NumStates(), 3);

  vfst = *pfst1_;
  Prune(&vfst, Weight(0.5), 3);
  ASSERT_TRUE(Verify(vfst));
  ASSERT_TRUE(Equal(*pfst2_, vfst));
}

TEST_F(PruneTest, ConstructivePrune) {
  VectorFst<Arc> nfst;

  VectorFst<Arc> vfst;

  Prune(*pfst1_, &vfst, Weight::One());
  ASSERT_TRUE(Verify(vfst));
  ASSERT_TRUE(Equal(*pfst2_, vfst));

  Prune(*pfst1_, &vfst, Weight(0.5));
  ASSERT_TRUE(Verify(vfst));
  ASSERT_TRUE(Equal(*pfst2_, vfst));

  Prune(*pfst1_, &vfst, Weight(0.5), 3);
  ASSERT_TRUE(Verify(vfst));
  ASSERT_TRUE(Equal(*pfst2_, vfst));

  Prune(*pfst1_, &vfst, Weight(pfst1_->NumStates()));
  ASSERT_TRUE(Verify(vfst));
  ASSERT_EQ(pfst1_->NumStates(), vfst.NumStates());

  Prune(*pfst1_, &vfst, Weight(0.5), 0);
  ASSERT_TRUE(Verify(vfst));
  ASSERT_TRUE(Equal(nfst, vfst));

  Prune(*pfst1_, &vfst, Weight(-1.0));
  ASSERT_TRUE(Verify(vfst));
  ASSERT_TRUE(Equal(nfst, vfst));

  Prune(nfst, &vfst, Weight(0.5));
  ASSERT_TRUE(Verify(vfst));
  ASSERT_TRUE(Equal(nfst, vfst));

  Prune(nfst, &vfst, Weight(-1.0));
  ASSERT_TRUE(Verify(vfst));
  ASSERT_TRUE(Equal(nfst, vfst));
}

TEST_F(PruneTest, FstClassPrune) {
  namespace s = fst::script;

  s::VectorFstClass pfst1(*pfst1_);
  s::VectorFstClass pfst2(*pfst2_);
  s::VectorFstClass vfst(pfst1.ArcType());
  const s::WeightClass threshold(s::WeightClass::One(vfst.WeightType()));
  Prune(pfst1, &vfst, threshold);
  ASSERT_TRUE(Equal(pfst2, vfst));
}

// Builds a single-path FST where backward ShortestDistance computes
// -1.0f + (4e-8f + 4e-8f) = -0.99999994f, while forward accumulation in Prune
// computes (-1.0f + 4e-8f) + 4e-8f = -0.99999988f (1 ULP larger) on both arc
// 1 -> 2 and state 2's final weight.
VectorFst<Arc> MakeFloatNonAssociativePathFst() {
  VectorFst<Arc> fst;
  fst.AddStates(3);
  fst.SetStart(0);
  fst.AddArc(0, Arc(1, 1, Weight(-1.0f), 1));
  fst.AddArc(1, Arc(2, 2, Weight(4e-8f), 2));
  fst.SetFinal(2, Weight(4e-8f));
  return fst;
}

// Verifies that destructive and constructive Prune keep an optimal path whose
// forward weight rounds up within delta, while delta = 0.0f enforces exact
// comparison.
TEST(PruneToleranceTest, KeepsShortestPathWithinDelta) {
  const VectorFst<Arc> ifst = MakeFloatNonAssociativePathFst();

  VectorFst<Arc> destructive_fst(ifst);
  Prune(&destructive_fst, Weight::One());
  ASSERT_TRUE(Verify(destructive_fst));
  EXPECT_TRUE(Equal(ifst, destructive_fst));

  VectorFst<Arc> constructive_fst;
  Prune(ifst, &constructive_fst, Weight::One());
  ASSERT_TRUE(Verify(constructive_fst));
  EXPECT_TRUE(Equal(ifst, constructive_fst));

  VectorFst<Arc> expected_zero_delta;
  expected_zero_delta.AddStates(2);
  expected_zero_delta.SetStart(0);
  expected_zero_delta.AddArc(0, Arc(1, 1, Weight(-1.0f), 1));

  VectorFst<Arc> destructive_zero_delta(ifst);
  Prune(&destructive_zero_delta, Weight::One(), kNoStateId, /*delta=*/0.0f);
  ASSERT_TRUE(Verify(destructive_zero_delta));
  EXPECT_TRUE(Equal(expected_zero_delta, destructive_zero_delta));
  EXPECT_EQ(ShortestDistance(destructive_zero_delta), Weight::Zero());

  VectorFst<Arc> constructive_zero_delta;
  Prune(ifst, &constructive_zero_delta, Weight::One(), kNoStateId,
        /*delta=*/0.0f);
  ASSERT_TRUE(Verify(constructive_zero_delta));
  EXPECT_TRUE(Equal(expected_zero_delta, constructive_zero_delta));
  EXPECT_EQ(ShortestDistance(constructive_zero_delta), Weight::Zero());
}

// Verifies that a negative weight_threshold (even smaller in magnitude than
// kDelta) or an FST with no start state produces an empty FST.
TEST(PruneToleranceTest, NegativeThresholdOrUnsetStartClearsFst) {
  const VectorFst<Arc> ifst = MakeFloatNonAssociativePathFst();

  VectorFst<Arc> destructive_fst(ifst);
  Prune(&destructive_fst, Weight(-1e-5f));
  ASSERT_TRUE(Verify(destructive_fst));
  EXPECT_EQ(destructive_fst.NumStates(), 0);

  VectorFst<Arc> constructive_fst;
  Prune(ifst, &constructive_fst, Weight(-1e-5f));
  ASSERT_TRUE(Verify(constructive_fst));
  EXPECT_EQ(constructive_fst.NumStates(), 0);

  VectorFst<Arc> no_start_fst;
  no_start_fst.AddStates(2);
  Prune(&no_start_fst, Weight::One());
  ASSERT_TRUE(Verify(no_start_fst));
  EXPECT_EQ(no_start_fst.NumStates(), 0);
}

// Non-commutative left-and-right-distributive bounded path semiring: strings
// with concatenation as Times and shortlex minimum as Plus. When kReverse is
// true, ties compare right-to-left so Reverse() reverses Times while preserving
// Plus.
template <bool kReverse = false>
class ShortLexWeight {
 public:
  using ReverseWeight = ShortLexWeight<!kReverse>;

  enum class State : uint8_t { kZero, kFinite, kNoWeight };

  ShortLexWeight() = default;
  explicit ShortLexWeight(std::string value)
      : state_(State::kFinite), value_(std::move(value)) {}

  static const ShortLexWeight& Zero() {
    static const absl::NoDestructor<ShortLexWeight> zero{
        ShortLexWeight(State::kZero)};
    return *zero;
  }

  static const ShortLexWeight& One() {
    static const absl::NoDestructor<ShortLexWeight> one{std::string{}};
    return *one;
  }

  static const ShortLexWeight& NoWeight() {
    static const absl::NoDestructor<ShortLexWeight> no_weight{
        ShortLexWeight(State::kNoWeight)};
    return *no_weight;
  }

  static const std::string& Type() {
    static const absl::NoDestructor<std::string> type(
        kReverse ? "reverse_shortlex" : "shortlex");
    return *type;
  }

  static constexpr uint64_t Properties() {
    return kLeftSemiring | kRightSemiring | kIdempotent | kPath;
  }

  bool Member() const { return state_ != State::kNoWeight; }
  State GetState() const { return state_; }
  const std::string& Value() const { return value_; }

  ReverseWeight Reverse() const {
    if (state_ == State::kNoWeight) return ReverseWeight::NoWeight();
    if (state_ == State::kZero) return ReverseWeight::Zero();
    return ReverseWeight(std::string(value_.rbegin(), value_.rend()));
  }

  std::istream& Read(std::istream& strm) {
    uint8_t state = 0;
    size_t len = 0;
    strm.read(reinterpret_cast<char*>(&state), sizeof(state));
    strm.read(reinterpret_cast<char*>(&len), sizeof(len));
    state_ = static_cast<State>(state);
    value_.resize(len);
    if (len > 0) strm.read(value_.data(), len);
    return strm;
  }

  std::ostream& Write(std::ostream& strm) const {
    const auto state = static_cast<uint8_t>(state_);
    const size_t len = value_.size();
    strm.write(reinterpret_cast<const char*>(&state), sizeof(state));
    strm.write(reinterpret_cast<const char*>(&len), sizeof(len));
    if (len > 0) strm.write(value_.data(), len);
    return strm;
  }

 private:
  explicit ShortLexWeight(State state) : state_(state) {}

  State state_ = State::kZero;
  std::string value_;
};

template <bool kReverse>
bool operator==(const ShortLexWeight<kReverse>& w1,
                const ShortLexWeight<kReverse>& w2) {
  return w1.GetState() == w2.GetState() && w1.Value() == w2.Value();
}

template <bool kReverse>
bool operator!=(const ShortLexWeight<kReverse>& w1,
                const ShortLexWeight<kReverse>& w2) {
  return !(w1 == w2);
}

template <bool kReverse>
bool ApproxEqual(const ShortLexWeight<kReverse>& w1,
                 const ShortLexWeight<kReverse>& w2, float = kDelta) {
  return w1 == w2;
}

template <bool kReverse>
ShortLexWeight<kReverse> Plus(const ShortLexWeight<kReverse>& w1,
                              const ShortLexWeight<kReverse>& w2) {
  if (!w1.Member() || !w2.Member()) return ShortLexWeight<kReverse>::NoWeight();
  if (w1 == ShortLexWeight<kReverse>::Zero()) return w2;
  if (w2 == ShortLexWeight<kReverse>::Zero()) return w1;
  if (w1.Value().size() != w2.Value().size()) {
    return w1.Value().size() < w2.Value().size() ? w1 : w2;
  }
  if constexpr (kReverse) {
    return std::lexicographical_compare(w1.Value().rbegin(), w1.Value().rend(),
                                        w2.Value().rbegin(), w2.Value().rend())
               ? w1
               : w2;
  } else {
    return w1.Value() < w2.Value() ? w1 : w2;
  }
}

template <bool kReverse>
ShortLexWeight<kReverse> Times(const ShortLexWeight<kReverse>& w1,
                               const ShortLexWeight<kReverse>& w2) {
  if (!w1.Member() || !w2.Member()) return ShortLexWeight<kReverse>::NoWeight();
  if (w1 == ShortLexWeight<kReverse>::Zero() ||
      w2 == ShortLexWeight<kReverse>::Zero()) {
    return ShortLexWeight<kReverse>::Zero();
  }
  return ShortLexWeight<kReverse>(w1.Value() + w2.Value());
}

template <bool kReverse>
ShortLexWeight<kReverse> Divide(const ShortLexWeight<kReverse>&,
                                const ShortLexWeight<kReverse>&,
                                DivideType = DIVIDE_ANY) {
  return ShortLexWeight<kReverse>::NoWeight();
}

template <bool kReverse>
std::ostream& operator<<(std::ostream& strm,
                         const ShortLexWeight<kReverse>& w) {
  if (!w.Member()) return strm << "NoWeight";
  if (w == ShortLexWeight<kReverse>::Zero()) return strm << "Zero";
  return strm << '"' << w.Value() << '"';
}

// One-sided path weight for testing script::Prune distributivity guards.
template <uint64_t kDistFlag>
class OneSidedPathWeight {
 public:
  static constexpr uint64_t kOtherDistFlag =
      kDistFlag == kLeftSemiring ? kRightSemiring : kLeftSemiring;
  using ReverseWeight = OneSidedPathWeight<kOtherDistFlag>;

  OneSidedPathWeight() = default;

  static constexpr OneSidedPathWeight Zero() {
    return OneSidedPathWeight(false, true);
  }

  static constexpr OneSidedPathWeight One() {
    return OneSidedPathWeight(false, false);
  }

  static constexpr OneSidedPathWeight NoWeight() {
    return OneSidedPathWeight(true, false);
  }

  static const std::string& Type() {
    static const absl::NoDestructor<std::string> type(
        kDistFlag == kLeftSemiring ? "left_only_path" : "right_only_path");
    return *type;
  }

  static constexpr uint64_t Properties() {
    return kDistFlag | kIdempotent | kPath;
  }

  bool Member() const { return !no_weight_; }
  bool IsZero() const { return is_zero_; }

  ReverseWeight Reverse() const {
    if (no_weight_) return ReverseWeight::NoWeight();
    return is_zero_ ? ReverseWeight::Zero() : ReverseWeight::One();
  }

  std::istream& Read(std::istream& strm) {
    strm.read(reinterpret_cast<char*>(&no_weight_), sizeof(no_weight_));
    strm.read(reinterpret_cast<char*>(&is_zero_), sizeof(is_zero_));
    return strm;
  }

  std::ostream& Write(std::ostream& strm) const {
    strm.write(reinterpret_cast<const char*>(&no_weight_), sizeof(no_weight_));
    strm.write(reinterpret_cast<const char*>(&is_zero_), sizeof(is_zero_));
    return strm;
  }

 private:
  constexpr OneSidedPathWeight(bool no_weight, bool is_zero)
      : no_weight_(no_weight), is_zero_(is_zero) {}

  bool no_weight_ = false;
  bool is_zero_ = true;
};

template <uint64_t kDistFlag>
bool operator==(const OneSidedPathWeight<kDistFlag>& w1,
                const OneSidedPathWeight<kDistFlag>& w2) {
  return w1.Member() == w2.Member() && w1.IsZero() == w2.IsZero();
}

template <uint64_t kDistFlag>
bool operator!=(const OneSidedPathWeight<kDistFlag>& w1,
                const OneSidedPathWeight<kDistFlag>& w2) {
  return !(w1 == w2);
}

template <uint64_t kDistFlag>
OneSidedPathWeight<kDistFlag> Plus(const OneSidedPathWeight<kDistFlag>& w1,
                                   const OneSidedPathWeight<kDistFlag>& w2) {
  if (!w1.Member() || !w2.Member()) {
    return OneSidedPathWeight<kDistFlag>::NoWeight();
  }
  return w1.IsZero() ? w2 : w1;
}

template <uint64_t kDistFlag>
OneSidedPathWeight<kDistFlag> Times(const OneSidedPathWeight<kDistFlag>& w1,
                                    const OneSidedPathWeight<kDistFlag>& w2) {
  if (!w1.Member() || !w2.Member()) {
    return OneSidedPathWeight<kDistFlag>::NoWeight();
  }
  return (w1.IsZero() || w2.IsZero()) ? OneSidedPathWeight<kDistFlag>::Zero()
                                      : OneSidedPathWeight<kDistFlag>::One();
}

template <uint64_t kDistFlag>
OneSidedPathWeight<kDistFlag> Divide(const OneSidedPathWeight<kDistFlag>&,
                                     const OneSidedPathWeight<kDistFlag>&,
                                     DivideType = DIVIDE_ANY) {
  return OneSidedPathWeight<kDistFlag>::NoWeight();
}

template <uint64_t kDistFlag>
std::ostream& operator<<(std::ostream& strm,
                         const OneSidedPathWeight<kDistFlag>& w) {
  if (!w.Member()) return strm << "NoWeight";
  return strm << (w.IsZero() ? "Zero" : "One");
}

template <class Arc>
void ExpectScriptPruneSetsError() {
  using Weight = typename Arc::Weight;
  VectorFst<Arc> ifst;
  ifst.AddStates(2);
  ifst.SetStart(0);
  ifst.SetFinal(1, Weight::One());
  ifst.AddArc(0, Arc(1, 1, Weight::One(), 1));

  const script::MutableFstClass ifst_class(ifst);
  VectorFst<Arc> ofst;
  script::MutableFstClass ofst_class(ofst);
  const script::WeightClass threshold(Weight::One());

  script::FstPruneArgs1 args1(ifst_class, &ofst_class, threshold, kNoStateId,
                              kDelta);
  script::Prune<Arc>(&args1);
  EXPECT_EQ(ofst_class.Properties(kError, false), kError);

  script::MutableFstClass mut_fst_class(ifst);
  script::FstPruneArgs2 args2(&mut_fst_class, threshold, kNoStateId, kDelta);
  script::Prune<Arc>(&args2);
  EXPECT_EQ(mut_fst_class.Properties(kError, false), kError);
}

TEST(PruneSemiringTest, NonCommutativeLeftAndRightDistributivePathSemiring) {
  using SLWeight = ShortLexWeight<false>;
  using SLArc = ArcTpl<SLWeight>;
  static_assert((SLWeight::Properties() & kCommutative) == 0);

  VectorFst<SLArc> ifst;
  ifst.AddStates(2);
  ifst.SetStart(0);
  ifst.SetFinal(1, SLWeight::One());
  ifst.AddArc(0, SLArc(1, 1, SLWeight("1"), 1));
  ifst.AddArc(0, SLArc(2, 2, SLWeight("11"), 1));
  ifst.AddArc(0, SLArc(3, 3, SLWeight("12"), 1));
  ifst.AddArc(0, SLArc(4, 4, SLWeight("21"), 1));
  ifst.AddArc(0, SLArc(5, 5, SLWeight("22"), 1));

  auto collect_labels = [](const Fst<SLArc>& fst) {
    std::vector<SLArc::Label> labels;
    for (ArcIterator<Fst<SLArc>> aiter(fst, fst.Start()); !aiter.Done();
         aiter.Next()) {
      labels.push_back(aiter.Value().ilabel);
    }
    return labels;
  };

  // threshold_initial = false: limit = Times("1", "2") = "12".
  VectorFst<SLArc> right_pruned(ifst);
  Prune(&right_pruned, SLWeight("2"));
  ASSERT_TRUE(Verify(right_pruned));
  EXPECT_THAT(collect_labels(right_pruned), ::testing::ElementsAre(1, 2, 3));

  VectorFst<SLArc> right_pruned_out;
  Prune(ifst, &right_pruned_out, SLWeight("2"));
  ASSERT_TRUE(Verify(right_pruned_out));
  EXPECT_TRUE(Equal(right_pruned, right_pruned_out));

  // threshold_initial = true: limit = Times("2", "1") = "21".
  const PruneOptions<SLArc, AnyArcFilter<SLArc>> left_opts(
      SLWeight("2"), kNoStateId, AnyArcFilter<SLArc>(), nullptr, kDelta,
      /*threshold_initial=*/true);
  VectorFst<SLArc> left_pruned(ifst);
  Prune(&left_pruned, left_opts);
  ASSERT_TRUE(Verify(left_pruned));
  EXPECT_THAT(collect_labels(left_pruned), ::testing::ElementsAre(1, 2, 3, 4));

  VectorFst<SLArc> left_pruned_out;
  Prune(ifst, &left_pruned_out, left_opts);
  ASSERT_TRUE(Verify(left_pruned_out));
  EXPECT_TRUE(Equal(left_pruned, left_pruned_out));

  // Both script::Prune overloads succeed for this non-commutative semiring.
  const script::MutableFstClass ifst_class(ifst);
  script::MutableFstClass ofst_class(VectorFst<SLArc>{});
  const script::WeightClass threshold(SLWeight("2"));
  script::FstPruneArgs1 args1(ifst_class, &ofst_class, threshold, kNoStateId,
                              kDelta);
  script::Prune<SLArc>(&args1);
  EXPECT_EQ(ofst_class.Properties(kError, false), 0);
  EXPECT_TRUE(Equal(right_pruned, *ofst_class.GetFst<SLArc>()));

  script::MutableFstClass mut_fst_class(ifst);
  script::FstPruneArgs2 args2(&mut_fst_class, threshold, kNoStateId, kDelta);
  script::Prune<SLArc>(&args2);
  EXPECT_EQ(mut_fst_class.Properties(kError, false), 0);
  EXPECT_TRUE(Equal(right_pruned, *mut_fst_class.GetFst<SLArc>()));
}

TEST(PruneSemiringTest, ScriptPruneRejectsOneSidedPathSemirings) {
  const absl::FlagSaver fs;
  absl::SetFlag(&FLAGS_fst_error_fatal, false);

  using LeftOnlyWeight = OneSidedPathWeight<kLeftSemiring>;
  using RightOnlyWeight = OneSidedPathWeight<kRightSemiring>;
  static_assert(
      (LeftOnlyWeight::ReverseWeight::Properties() & kRightSemiring) != 0);
  static_assert((RightOnlyWeight::Properties() & kRightSemiring) != 0);

  ExpectScriptPruneSetsError<ArcTpl<LeftOnlyWeight>>();
  ExpectScriptPruneSetsError<ArcTpl<RightOnlyWeight>>();
}

}  // namespace
}  // namespace fst
