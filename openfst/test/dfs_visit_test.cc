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

#include <cstdint>
#include <vector>

#include "gmock/gmock.h"
#include "gtest/gtest.h"
#include "openfst/lib/arc-map.h"
#include "openfst/lib/arc.h"
#include "openfst/lib/arcfilter.h"
#include "openfst/lib/cc-visitors.h"
#include "openfst/lib/dfs-visit.h"
#include "openfst/lib/fst.h"
#include "openfst/lib/properties.h"
#include "openfst/lib/vector-fst.h"

namespace fst {
namespace {

using ::testing::ElementsAre;
using ::testing::IsEmpty;

using Arc = StdArc;
using StateId = Arc::StateId;
using Weight = Arc::Weight;

class OrderRecordingVisitor {
 public:
  explicit OrderRecordingVisitor(StateId abort_at = kNoStateId)
      : abort_at_(abort_at) {}

  void InitVisit(const Fst<Arc>&) const {}
  bool InitState(StateId s, StateId) {
    discovered_.push_back(s);
    return s != abort_at_;
  }
  constexpr bool TreeArc(StateId, const Arc&) const { return true; }
  constexpr bool BackArc(StateId, const Arc&) const { return true; }
  constexpr bool ForwardOrCrossArc(StateId, const Arc&) const { return true; }
  void FinishState(StateId s, StateId, const Arc*) { finished_.push_back(s); }
  void FinishVisit() const {}

  const std::vector<StateId>& Discovered() const { return discovered_; }
  const std::vector<StateId>& Finished() const { return finished_; }

 private:
  StateId abort_at_;
  std::vector<StateId> discovered_;
  std::vector<StateId> finished_;
};

class AbortingVisitor {
 public:
  explicit AbortingVisitor(StateId abort_at)
      : abort_at_(abort_at), aborted_(false) {}

  void InitVisit(const Fst<Arc>&) const {}
  bool InitState(StateId s, StateId) {
    if (s == abort_at_) {
      aborted_ = true;
      return false;
    }
    return true;
  }
  constexpr bool TreeArc(StateId, const Arc&) const { return true; }
  constexpr bool BackArc(StateId, const Arc&) const { return true; }
  constexpr bool ForwardOrCrossArc(StateId, const Arc&) const { return true; }
  void FinishState(StateId, StateId, const Arc*) const {}
  void FinishVisit() const {}

  bool Aborted() const { return aborted_; }

 private:
  const StateId abort_at_;
  bool aborted_;
};

TEST(DfsVisitTest, SimpleDagTraversal) {
  VectorFst<Arc> fst;
  const auto s0 = fst.AddState();
  const auto s1 = fst.AddState();
  const auto s2 = fst.AddState();
  fst.SetStart(s0);
  fst.SetFinal(s2, Weight::One());
  fst.AddArc(s0, Arc(1, 1, Weight::One(), s1));
  fst.AddArc(s1, Arc(2, 2, Weight::One(), s2));

  OrderRecordingVisitor visitor;
  DfsVisit(fst, &visitor, AnyArcFilter<Arc>());

  EXPECT_THAT(visitor.Discovered(), ElementsAre(0, 1, 2));
  EXPECT_THAT(visitor.Finished(), ElementsAre(2, 1, 0));
}

TEST(DfsVisitTest, EarlyAbort) {
  VectorFst<Arc> fst;
  const auto s0 = fst.AddState();
  const auto s1 = fst.AddState();
  fst.SetStart(s0);
  fst.AddArc(s0, Arc(1, 1, Weight::One(), s1));

  AbortingVisitor visitor(1);
  DfsVisit(fst, &visitor, AnyArcFilter<Arc>());
  EXPECT_TRUE(visitor.Aborted());
}

TEST(DfsVisitTest, SccVisitorAcyclic) {
  VectorFst<Arc> fst;
  const auto s0 = fst.AddState();
  const auto s1 = fst.AddState();
  fst.SetStart(s0);
  fst.SetFinal(s1, Weight::One());
  fst.AddArc(s0, Arc(1, 1, Weight::One(), s1));

  std::vector<StateId> scc;
  std::vector<bool> access;
  std::vector<bool> coaccess;
  uint64_t props = 0;
  SccVisitor<Arc> scc_visitor(&scc, &access, &coaccess, &props);
  DfsVisit(fst, &scc_visitor, AnyArcFilter<Arc>());

  EXPECT_THAT(scc, ElementsAre(0, 1));
  EXPECT_THAT(access, ElementsAre(true, true));
  EXPECT_THAT(coaccess, ElementsAre(true, true));
  EXPECT_FALSE(props & kCyclic);
}

TEST(DfsVisitTest, SccVisitorCyclic) {
  VectorFst<Arc> fst;
  const auto s0 = fst.AddState();
  const auto s1 = fst.AddState();
  const auto s2 = fst.AddState();
  fst.SetStart(s0);
  fst.SetFinal(s2, Weight::One());
  fst.AddArc(s0, Arc(1, 1, Weight::One(), s1));
  fst.AddArc(s1, Arc(2, 2, Weight::One(), s2));
  // Cycle between 1 and 2.
  fst.AddArc(s2, Arc(3, 3, Weight::One(), s1));

  std::vector<StateId> scc;
  std::vector<bool> access;
  std::vector<bool> coaccess;
  uint64_t props = 0;
  SccVisitor<Arc> scc_visitor(&scc, &access, &coaccess, &props);
  DfsVisit(fst, &scc_visitor, AnyArcFilter<Arc>());

  EXPECT_EQ(scc.size(), 3);
  EXPECT_EQ(scc[1], scc[2]);
  EXPECT_NE(scc[0], scc[1]);
  EXPECT_TRUE(props & kCyclic);
}

// Verifies DfsVisit lazily constructs StateIterator to discover unreachable
// states beyond Start() in a non-expanded FST.
TEST(DfsVisitTest, NonExpandedFstWithUnreachableState) {
  VectorFst<Arc> base;
  const auto s0 = base.AddState();
  base.AddState();  // Unreachable state 1.
  base.SetStart(s0);

  ArcMapFst<Arc, Arc, IdentityArcMapper<Arc>> non_expanded(
      base, IdentityArcMapper<Arc>());
  ASSERT_EQ(non_expanded.Properties(kExpanded, false), 0);
  ASSERT_FALSE(non_expanded.NumStatesIfKnown().has_value());

  OrderRecordingVisitor visitor;
  DfsVisit(non_expanded, &visitor, AnyArcFilter<Arc>(), /*access_only=*/false);
  EXPECT_THAT(visitor.Discovered(), ElementsAre(0, 1));
  EXPECT_THAT(visitor.Finished(), ElementsAre(0, 1));
}

// Verifies DfsVisit stops immediately on early abort without scanning for
// unreachable states.
TEST(DfsVisitTest, EarlyAbortSkipsUnreachableStates) {
  VectorFst<Arc> base;
  const auto s0 = base.AddState();
  base.AddState();  // Unreachable state 1.
  base.SetStart(s0);

  ArcMapFst<Arc, Arc, IdentityArcMapper<Arc>> non_expanded(
      base, IdentityArcMapper<Arc>());
  ASSERT_EQ(non_expanded.Properties(kExpanded, false), 0);
  ASSERT_FALSE(non_expanded.NumStatesIfKnown().has_value());

  OrderRecordingVisitor visitor(/*abort_at=*/s0);
  DfsVisit(non_expanded, &visitor, AnyArcFilter<Arc>(), /*access_only=*/false);
  EXPECT_THAT(visitor.Discovered(), ElementsAre(0));
  EXPECT_THAT(visitor.Finished(), ElementsAre(0));
}

// Verifies DfsVisit visits no states when Start() == kNoStateId.
TEST(DfsVisitTest, EmptyFsts) {
  VectorFst<Arc> empty;
  OrderRecordingVisitor expanded_visitor;
  DfsVisit(empty, &expanded_visitor, AnyArcFilter<Arc>());
  EXPECT_THAT(expanded_visitor.Discovered(), IsEmpty());

  ArcMapFst<Arc, Arc, IdentityArcMapper<Arc>> non_expanded_empty(
      empty, IdentityArcMapper<Arc>());
  OrderRecordingVisitor non_expanded_visitor;
  DfsVisit(non_expanded_empty, &non_expanded_visitor, AnyArcFilter<Arc>());
  EXPECT_THAT(non_expanded_visitor.Discovered(), IsEmpty());

  // Start() == kNoStateId is treated as an empty FST even if states were added.
  VectorFst<Arc> startless;
  startless.AddState();
  ASSERT_EQ(startless.Start(), kNoStateId);
  OrderRecordingVisitor startless_visitor;
  DfsVisit(startless, &startless_visitor, AnyArcFilter<Arc>());
  EXPECT_THAT(startless_visitor.Discovered(), IsEmpty());
}

}  // namespace
}  // namespace fst
