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
// Unit test for visitors.

#include "openfst/lib/visit.h"

#include <memory>
#include <string>
#include <vector>

#include "openfst/compat/file_path.h"
#include "gmock/gmock.h"
#include "gtest/gtest.h"
#include "openfst/lib/arc-map.h"
#include "openfst/lib/arc.h"
#include "openfst/lib/arcfilter.h"
#include "openfst/lib/equivalent.h"
#include "openfst/lib/fst.h"
#include "openfst/lib/properties.h"
#include "openfst/lib/queue.h"
#include "openfst/lib/vector-fst.h"
#include "openfst/lib/verify.h"

namespace fst {
namespace {

using ::testing::ElementsAre;
using ::testing::IsEmpty;

using Arc = StdArc;
using StateId = Arc::StateId;

class OrderRecordingVisitor {
 public:
  explicit OrderRecordingVisitor(StateId abort_at = kNoStateId)
      : abort_at_(abort_at) {}

  void InitVisit(const Fst<Arc>&) const {}
  bool InitState(StateId s, StateId) {
    discovered_.push_back(s);
    return s != abort_at_;
  }
  constexpr bool WhiteArc(StateId, const Arc&) const { return true; }
  constexpr bool GreyArc(StateId, const Arc&) const { return true; }
  constexpr bool BlackArc(StateId, const Arc&) const { return true; }
  void FinishState(StateId s) { finished_.push_back(s); }
  void FinishVisit() const {}

  const std::vector<StateId>& Discovered() const { return discovered_; }
  const std::vector<StateId>& Finished() const { return finished_; }

 private:
  StateId abort_at_;
  std::vector<StateId> discovered_;
  std::vector<StateId> finished_;
};

class VisitTest : public testing::Test {
 protected:
  void SetUp() override {
    const std::string path = JoinPath(
        std::string("."), "openfst/test/testdata/visit");
    const std::string visit1_name = JoinPath(path, "v1.fst");
    const std::string visit2_name = JoinPath(path, "v2.fst");
    const std::string visit3_name = JoinPath(path, "v3.fst");
    const std::string visit4_name = JoinPath(path, "v4.fst");

    vfst1_.reset(VectorFst<Arc>::Read(visit1_name));
    vfst2_.reset(VectorFst<Arc>::Read(visit2_name));
    vfst3_.reset(VectorFst<Arc>::Read(visit3_name));
    vfst4_.reset(VectorFst<Arc>::Read(visit4_name));
  }

  std::unique_ptr<const VectorFst<Arc>> vfst1_;
  std::unique_ptr<const VectorFst<Arc>> vfst2_;
  std::unique_ptr<const VectorFst<Arc>> vfst3_;
  std::unique_ptr<const VectorFst<Arc>> vfst4_;
};

TEST_F(VisitTest, DfsVisit) {
  VectorFst<Arc> nfst1;
  VectorFst<Arc> nfst2;
  CopyVisitor<Arc> ncopy_visitor(&nfst2);
  LifoQueue<StateId> nlifo_queue;
  Visit(nfst1, &ncopy_visitor, &nlifo_queue);
  ASSERT_TRUE(Verify(nfst2));
  ASSERT_TRUE(Equivalent(nfst1, nfst2));

  VectorFst<Arc> cfst1;
  CopyVisitor<Arc> copy_visitor1(&cfst1);
  LifoQueue<StateId> lifo_queue1;
  Visit(*vfst1_, &copy_visitor1, &lifo_queue1);
  ASSERT_TRUE(Verify(cfst1));
  ASSERT_TRUE(Equivalent(*vfst1_, cfst1));

  PartialCopyVisitor<Arc> copy_visitor2(&cfst1, 3);
  Visit(*vfst1_, &copy_visitor2, &lifo_queue1);
  ASSERT_TRUE(Verify(cfst1));
  ASSERT_TRUE(Equivalent(*vfst2_, cfst1));
}

TEST_F(VisitTest, BfsVisit) {
  VectorFst<Arc> nfst1;
  VectorFst<Arc> nfst2;
  CopyVisitor<Arc> ncopy_visitor(&nfst2);
  FifoQueue<StateId> nfifo_queue;
  Visit(nfst1, &ncopy_visitor, &nfifo_queue);
  ASSERT_TRUE(Verify(nfst2));
  ASSERT_TRUE(Equivalent(nfst1, nfst2));

  VectorFst<Arc> cfst1;
  CopyVisitor<Arc> copy_visitor1(&cfst1);
  FifoQueue<StateId> fifo_queue1;
  Visit(*vfst1_, &copy_visitor1, &fifo_queue1);
  ASSERT_TRUE(Verify(cfst1));
  ASSERT_TRUE(Equivalent(*vfst1_, cfst1));

  PartialCopyVisitor<Arc> copy_visitor2(&cfst1, 3);
  Visit(*vfst1_, &copy_visitor2, &fifo_queue1);
  ASSERT_TRUE(Verify(cfst1));
  ASSERT_TRUE(Equivalent(*vfst3_, cfst1));

  VectorFst<Arc> cfst2;
  PartialCopyVisitor<Arc> copy_visitor3(&cfst2, 3, false, false);
  Visit(*vfst1_, &copy_visitor3, &fifo_queue1);
  ASSERT_TRUE(Verify(cfst2));
  ASSERT_TRUE(Equivalent(*vfst4_, cfst2));
}

// Verifies Visit lazily constructs StateIterator to discover unreachable states
// beyond Start() in a non-expanded FST.
TEST_F(VisitTest, NonExpandedFstWithUnreachableState) {
  VectorFst<Arc> base;
  const auto s0 = base.AddState();
  base.AddState();  // Unreachable state 1.
  base.SetStart(s0);

  ArcMapFst<Arc, Arc, IdentityArcMapper<Arc>> non_expanded(
      base, IdentityArcMapper<Arc>());
  ASSERT_EQ(non_expanded.Properties(kExpanded, false), 0);
  ASSERT_FALSE(non_expanded.NumStatesIfKnown().has_value());

  OrderRecordingVisitor visitor;
  FifoQueue<StateId> queue;
  Visit(non_expanded, &visitor, &queue, AnyArcFilter<Arc>(),
        /*access_only=*/false);
  EXPECT_THAT(visitor.Discovered(), ElementsAre(0, 1));
  EXPECT_THAT(visitor.Finished(), ElementsAre(0, 1));
}

// Verifies Visit stops immediately on early abort without scanning for
// unreachable states.
TEST_F(VisitTest, EarlyAbortSkipsUnreachableStates) {
  VectorFst<Arc> base;
  const auto s0 = base.AddState();
  base.AddState();  // Unreachable state 1.
  base.SetStart(s0);

  ArcMapFst<Arc, Arc, IdentityArcMapper<Arc>> non_expanded(
      base, IdentityArcMapper<Arc>());
  ASSERT_EQ(non_expanded.Properties(kExpanded, false), 0);
  ASSERT_FALSE(non_expanded.NumStatesIfKnown().has_value());

  OrderRecordingVisitor visitor(/*abort_at=*/s0);
  FifoQueue<StateId> queue;
  Visit(non_expanded, &visitor, &queue, AnyArcFilter<Arc>(),
        /*access_only=*/false);
  EXPECT_THAT(visitor.Discovered(), ElementsAre(0));
  EXPECT_THAT(visitor.Finished(), ElementsAre(0));
}

// Verifies Visit visits no states when Start() == kNoStateId.
TEST_F(VisitTest, EmptyFsts) {
  VectorFst<Arc> empty;
  OrderRecordingVisitor expanded_visitor;
  FifoQueue<StateId> expanded_queue;
  Visit(empty, &expanded_visitor, &expanded_queue);
  EXPECT_THAT(expanded_visitor.Discovered(), IsEmpty());

  ArcMapFst<Arc, Arc, IdentityArcMapper<Arc>> non_expanded_empty(
      empty, IdentityArcMapper<Arc>());
  OrderRecordingVisitor non_expanded_visitor;
  FifoQueue<StateId> non_expanded_queue;
  Visit(non_expanded_empty, &non_expanded_visitor, &non_expanded_queue);
  EXPECT_THAT(non_expanded_visitor.Discovered(), IsEmpty());

  // Start() == kNoStateId is treated as an empty FST even if states were added.
  VectorFst<Arc> startless;
  startless.AddState();
  ASSERT_EQ(startless.Start(), kNoStateId);
  OrderRecordingVisitor startless_visitor;
  FifoQueue<StateId> startless_queue;
  Visit(startless, &startless_visitor, &startless_queue);
  EXPECT_THAT(startless_visitor.Discovered(), IsEmpty());
}

}  // namespace
}  // namespace fst
