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
// Unit test for Topsort.

#include "openfst/lib/topsort.h"

#include <memory>
#include <string>
#include <vector>

#include "openfst/compat/file_path.h"
#include "gtest/gtest.h"
#include "openfst/lib/arc.h"
#include "openfst/lib/equal.h"
#include "openfst/lib/fst.h"
#include "openfst/lib/properties.h"
#include "openfst/lib/statesort.h"
#include "openfst/lib/vector-fst.h"
#include "openfst/lib/verify.h"

namespace fst {
namespace {

using Arc = StdArc;

class TopsortTest : public testing::Test {
 protected:
  void SetUp() override {
    const std::string path =
        JoinPath(std::string("."),
                       "openfst/test/testdata/topsort");
    const std::string topsort1_name = JoinPath(path, "t1.fst");
    const std::string topsort2_name = JoinPath(path, "t2.fst");
    const std::string topsort3_name = JoinPath(path, "t3.fst");

    // Acyclic and not top-sorted.
    tfst1_.reset(VectorFst<Arc>::Read(topsort1_name));
    // tfst2_ = TopSort(tfst1_).
    tfst2_.reset(VectorFst<Arc>::Read(topsort2_name));
    // Cyclic machine.
    tfst3_.reset(VectorFst<Arc>::Read(topsort3_name));
  }

  std::unique_ptr<const VectorFst<Arc>> tfst1_;
  std::unique_ptr<const VectorFst<Arc>> tfst2_;
  std::unique_ptr<const VectorFst<Arc>> tfst3_;
};

TEST_F(TopsortTest, Topsort) {
  VectorFst<Arc> nfst;

  VectorFst<Arc> vfst1(*tfst1_);
  VectorFst<Arc> vfst2(*tfst3_);

  bool is_acyclic = TopSort(&vfst1);
  ASSERT_TRUE(Verify(vfst1));
  ASSERT_TRUE(is_acyclic);
  ASSERT_TRUE(vfst1.Properties(kTopSorted, true));
  ASSERT_TRUE(vfst1.Properties(kAcyclic, true));
  ASSERT_TRUE(vfst1.Properties(kInitialAcyclic, true));
  ASSERT_TRUE(Equal(*tfst2_, vfst1));

  is_acyclic = TopSort(&vfst2);
  ASSERT_TRUE(Verify(vfst2));
  ASSERT_TRUE(vfst2.Properties(kNotTopSorted, true));
  ASSERT_TRUE(vfst2.Properties(kCyclic, true));
  ASSERT_FALSE(is_acyclic);

  is_acyclic = TopSort(&nfst);
  ASSERT_TRUE(Verify(nfst));
  ASSERT_TRUE(nfst.Properties(kTopSorted, true));
  ASSERT_TRUE(nfst.Properties(kAcyclic, true));
  ASSERT_TRUE(nfst.Properties(kInitialAcyclic, true));
  ASSERT_TRUE(nfst.Properties(kTopSorted, true));
  ASSERT_TRUE(nfst.Properties(kAcyclic, true));
  ASSERT_TRUE(nfst.Properties(kInitialAcyclic, true));
  ASSERT_TRUE(is_acyclic);
}

// Verifies StateSort reorders states and clears stale ordering properties on a
// startless non-empty FST while leaving Start() unset.
TEST(StateSortTest, StartlessNonEmptyFst) {
  VectorFst<Arc> fst;
  const auto s0 = fst.AddState();
  const auto s1 = fst.AddState();
  const auto s2 = fst.AddState();
  fst.SetFinal(s0, Arc::Weight(2.0f));
  fst.AddArc(s1, Arc(1, 1, Arc::Weight(0.5f), s0));
  fst.AddArc(s2, Arc(2, 2, Arc::Weight(1.5f), s1));
  ASSERT_EQ(fst.Start(), kNoStateId);
  ASSERT_TRUE(fst.Properties(kNotTopSorted, /*test=*/true) & kNotTopSorted);

  StateSort(&fst, std::vector<Arc::StateId>{2, 1, 0});

  EXPECT_EQ(fst.Start(), kNoStateId);
  EXPECT_EQ(fst.Properties(kError, /*test=*/false), 0);
  EXPECT_EQ(fst.Properties(kNotTopSorted, /*test=*/false), 0);
  EXPECT_TRUE(fst.Properties(kTopSorted, /*test=*/true) & kTopSorted);

  VectorFst<Arc> expected;
  const auto e0 = expected.AddState();
  const auto e1 = expected.AddState();
  const auto e2 = expected.AddState();
  expected.AddArc(e0, Arc(2, 2, Arc::Weight(1.5f), e1));
  expected.AddArc(e1, Arc(1, 1, Arc::Weight(0.5f), e2));
  expected.SetFinal(e2, Arc::Weight(2.0f));
  EXPECT_TRUE(Equal(expected, fst));
}

// Verifies StateSort preserves null FST properties on an empty FST with an
// empty order vector.
TEST(StateSortTest, EmptyFst) {
  VectorFst<Arc> empty;
  StateSort(&empty, std::vector<Arc::StateId>{});
  EXPECT_EQ(empty.Properties(kCopyProperties, /*test=*/false), kNullProperties);
  EXPECT_EQ(empty.NumStates(), 0);
  EXPECT_EQ(empty.Start(), kNoStateId);
}

}  // namespace
}  // namespace fst
