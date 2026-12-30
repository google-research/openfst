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
// Unit test for RmFinalEpsilon.

#include "openfst/lib/rmfinalepsilon.h"

#include <cstdint>
#include <istream>
#include <memory>
#include <ostream>
#include <string>

#include "openfst/compat/file_path.h"
#include "gtest/gtest.h"
#include "absl/base/no_destructor.h"
#include "openfst/lib/arc.h"
#include "openfst/lib/connect.h"
#include "openfst/lib/equal.h"
#include "openfst/lib/vector-fst.h"
#include "openfst/lib/verify.h"

namespace fst {
namespace {

using Arc = StdArc;

class RmFinalEpsilonTest : public testing::Test {
 protected:
  void SetUp() override {
    const std::string path = JoinPath(
        std::string("."),
        "openfst/test/testdata/rmfinalepsilon");
    const std::string rmeps1_name = JoinPath(path, "r1.fst");
    const std::string rmeps2_name = JoinPath(path, "r2.fst");

    rfst1_.reset(VectorFst<Arc>::Read(rmeps1_name));
    rfst2_.reset(VectorFst<Arc>::Read(rmeps2_name));
  }

  std::unique_ptr<const VectorFst<Arc>> rfst1_;
  std::unique_ptr<const VectorFst<Arc>> rfst2_;
};

TEST_F(RmFinalEpsilonTest, RmEpsilon) {
  VectorFst<Arc> nfst;

  VectorFst<Arc> vfst(*rfst1_);

  RmFinalEpsilon(&vfst);
  Connect(&vfst);
  ASSERT_TRUE(Verify(vfst));
  ASSERT_TRUE(Equal(*rfst2_, vfst));

  RmFinalEpsilon(&nfst);
  ASSERT_TRUE(Verify(nfst));
}

// Verifies RmFinalEpsilon handles a non-empty startless FST without indexing
// empty coaccessibility vectors and trims unreachable states.
TEST_F(RmFinalEpsilonTest, StartlessNonEmptyFst) {
  VectorFst<Arc> startless;
  startless.AddStates(2);
  startless.SetFinal(0, Arc::Weight::One());
  startless.SetFinal(1, Arc::Weight::One());
  startless.AddArc(0, Arc(0, 0, Arc::Weight::One(), 1));

  RmFinalEpsilon(&startless);
  EXPECT_EQ(startless.NumStates(), 0);
  EXPECT_TRUE(Verify(startless));
}

// Minimal multiplicative-monoid weight without kLeftSemiring or Plus(),
// verifying RmFinalEpsilon compiles without instantiating Plus().
class TimesOnlyWeight {
 public:
  TimesOnlyWeight() = default;
  explicit constexpr TimesOnlyWeight(int value) : value_(value) {}

  static constexpr TimesOnlyWeight Zero() { return TimesOnlyWeight(0); }
  static constexpr TimesOnlyWeight One() { return TimesOnlyWeight(1); }
  static const std::string& Type() {
    static const absl::NoDestructor<std::string> type("times_only");
    return *type;
  }
  static constexpr uint64_t Properties() { return 0; }

  int Value() const { return value_; }
  bool Member() const { return true; }

  std::istream& Read(std::istream& strm) {
    return strm.read(reinterpret_cast<char*>(&value_), sizeof(value_));
  }
  std::ostream& Write(std::ostream& strm) const {
    return strm.write(reinterpret_cast<const char*>(&value_), sizeof(value_));
  }

 private:
  int value_ = 0;
};

bool operator==(const TimesOnlyWeight& w1, const TimesOnlyWeight& w2) {
  return w1.Value() == w2.Value();
}

bool operator!=(const TimesOnlyWeight& w1, const TimesOnlyWeight& w2) {
  return !(w1 == w2);
}

TimesOnlyWeight Times(const TimesOnlyWeight& w1, const TimesOnlyWeight& w2) {
  return TimesOnlyWeight(w1.Value() * w2.Value());
}

std::ostream& operator<<(std::ostream& strm, const TimesOnlyWeight& w) {
  return strm << w.Value();
}

TEST(RmFinalEpsilonNonLeftSemiringTest, CompilesWithoutPlus) {
  using TimesOnlyArc = ArcTpl<TimesOnlyWeight>;

  // Single final-epsilon arc into a non-final state is folded via Times().
  VectorFst<TimesOnlyArc> single;
  single.AddStates(2);
  single.SetStart(0);
  single.SetFinal(1, TimesOnlyWeight(5));
  single.AddArc(0, TimesOnlyArc(0, 0, TimesOnlyWeight(3), 1));

  RmFinalEpsilon(&single);
  ASSERT_TRUE(Verify(single));
  EXPECT_EQ(single.NumStates(), 1);
  EXPECT_EQ(single.Final(0), TimesOnlyWeight(15));
  EXPECT_EQ(single.NumArcs(0), 0);

  // Without kLeftSemiring, at most one final-epsilon arc is folded into a
  // non-final state; the second arc is preserved.
  VectorFst<TimesOnlyArc> two_arcs;
  two_arcs.AddStates(3);
  two_arcs.SetStart(0);
  two_arcs.SetFinal(1, TimesOnlyWeight(5));
  two_arcs.SetFinal(2, TimesOnlyWeight(7));
  two_arcs.AddArc(0, TimesOnlyArc(0, 0, TimesOnlyWeight(2), 1));
  two_arcs.AddArc(0, TimesOnlyArc(0, 0, TimesOnlyWeight(3), 2));

  RmFinalEpsilon(&two_arcs);
  ASSERT_TRUE(Verify(two_arcs));
  EXPECT_EQ(two_arcs.Final(0), TimesOnlyWeight(10));
  EXPECT_EQ(two_arcs.NumArcs(0), 1);

  // An already-final state keeps its final-epsilon arc without merging.
  VectorFst<TimesOnlyArc> already_final;
  already_final.AddStates(2);
  already_final.SetStart(0);
  already_final.SetFinal(0, TimesOnlyWeight(4));
  already_final.SetFinal(1, TimesOnlyWeight(5));
  already_final.AddArc(0, TimesOnlyArc(0, 0, TimesOnlyWeight(2), 1));

  RmFinalEpsilon(&already_final);
  ASSERT_TRUE(Verify(already_final));
  EXPECT_EQ(already_final.Final(0), TimesOnlyWeight(4));
  EXPECT_EQ(already_final.NumArcs(0), 1);
}

}  // namespace
}  // namespace fst
