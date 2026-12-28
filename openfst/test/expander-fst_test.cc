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

#include "openfst/lib/expander-fst.h"

#include <cstddef>
#include <memory>
#include <type_traits>

#include "gtest/gtest.h"
#include "absl/base/options.h"
#include "openfst/lib/arc.h"
#include "openfst/lib/cache.h"
#include "openfst/lib/equal.h"
#include "openfst/lib/expanded-fst.h"
#include "openfst/lib/expander-cache.h"
#include "openfst/lib/fst.h"
#include "openfst/lib/symbol-table.h"
#include "openfst/lib/vector-fst.h"

namespace fst {

class ExpanderFstTest : public testing::Test {};

class TestExpand {
 public:
  using Arc = StdArc;
  using StateId = StdArc::StateId;

  TestExpand() = default;

  const SymbolTable* InputSymbols() { return nullptr; }
  const SymbolTable* OutputSymbols() { return nullptr; }

  StateId NumStates() const { return 11; }
  StateId Start() const { return 0; }

  template <class State>
  void Expand(StateId state_id, State* state) {
    if (state_id < 9) {
      state->AddArc(StdArc(0, 0, StdArc::Weight::One(), state_id + 1));
    }
    if (state_id < 10) {
      state->AddArc(StdArc(0, 0, StdArc::Weight::One(), state_id + 2));
    }
    if (state_id == 10) {
      state->SetFinal(StdArc::Weight(1.0f));
    }
  }
};

class CountingExpand {
 public:
  using Arc = StdArc;
  using StateId = StdArc::StateId;

  CountingExpand() = default;

  const SymbolTable* InputSymbols() { return nullptr; }
  const SymbolTable* OutputSymbols() { return nullptr; }

  StateId NumStates() const { return 11; }
  StateId Start() const { return 0; }

  template <class State>
  void Expand(StateId state_id, State* state) {
    ++expansions_;
    if (state_id < 9) {
      state->AddArc(StdArc(0, 0, StdArc::Weight::One(), state_id + 1));
    }
    if (state_id < 10) {
      state->AddArc(StdArc(0, 0, StdArc::Weight::One(), state_id + 2));
    }
    if (state_id == 10) {
      state->SetFinal(StdArc::Weight(1.0f));
    }
  }

  int expansions() const { return expansions_; }
  void reset_expansions() { expansions_ = 0; }

 private:
  int expansions_ = 0;
};

TEST_F(ExpanderFstTest, SimpleExpander) {
  ExpanderFst<TestExpand> fst(std::make_shared<TestExpand>());
  ASSERT_EQ(11, CountStates(fst));
  EXPECT_EQ(2, fst.NumArcs(0));
  EXPECT_EQ(2, fst.NumArcs(1));

  ArcIterator<ExpanderFst<TestExpand>> custom_ai(fst, fst.Start());

  // Test arc iterator state ref-counting.
  ArcIterator<StdFst> aiter1(fst, 0);
  ArcIterator<StdFst> aiter2(fst, 1);
  EXPECT_EQ(1, aiter1.Value().nextstate);
  EXPECT_EQ(2, aiter2.Value().nextstate);

  VectorFst<StdArc> vfst(fst);
  EXPECT_TRUE(Equal(fst, vfst));
}

template <class Cache>
void TestCopyExpanderFst() {
  auto expander = std::make_shared<CountingExpand>();
  using TestFst = ExpanderFst<CountingExpand, Cache>;
  TestFst fst(expander);
  EXPECT_EQ(fst.NumArcs(0), 2);
  EXPECT_EQ(expander->expansions(), 1);

  // Shallow copy (safe = false) shares the cache.
  std::unique_ptr<TestFst> copy(fst.Copy(/*safe=*/false));
  EXPECT_EQ(copy->GetCache(), fst.GetCache());
  EXPECT_EQ(copy->GetExpander(), fst.GetExpander());
  EXPECT_EQ(CountStates(fst), CountStates(*copy));

  // Safe copy (safe = true) gets an independent cache initialized from the
  // existing cache, so already-cached states are not re-expanded.
  expander->reset_expansions();
  std::unique_ptr<TestFst> safe_copy(fst.Copy(/*safe=*/true));
  EXPECT_NE(safe_copy->GetCache(), fst.GetCache());
  EXPECT_EQ(safe_copy->GetExpander(), fst.GetExpander());
  EXPECT_EQ(safe_copy->NumArcs(0), 2);
  EXPECT_EQ(expander->expansions(), 0);
  EXPECT_EQ(CountStates(fst), CountStates(*safe_copy));

  TestFst safe_ctor_copy(fst, /*safe=*/true);
  EXPECT_NE(safe_ctor_copy.GetCache(), fst.GetCache());
  EXPECT_EQ(CountStates(fst), CountStates(safe_ctor_copy));

  TestFst other_copy = fst;
  EXPECT_EQ(other_copy.GetCache(), fst.GetCache());
  EXPECT_EQ(CountStates(fst), CountStates(other_copy));
}

TEST_F(ExpanderFstTest, CopyExpanderFst) {
  TestCopyExpanderFst<DefaultExpanderCache<CountingExpand>>();
  TestCopyExpanderFst<HashExpanderCache<StdArc>>();
}

// Check difficult order of ArcIterator references.
TEST_F(ExpanderFstTest, NoGcKeepOneExpanderCache) {
  using Cache = NoGcKeepOneExpanderCache<StdArc>;
  ExpanderFst<TestExpand, Cache> fst(std::make_shared<TestExpand>());
  using ArcIter = ArcIterator<StdFst>;
  {
    ArcIter a_0(fst, 0);
    {
      ArcIter a_1(fst, 1);
      ArcIter a_2(fst, 2);
    }
    ArcIter a_2(fst, 2);
    ArcIter a_1(fst, 1);
    EXPECT_EQ(1, a_0.Value().nextstate);
    EXPECT_EQ(2, a_1.Value().nextstate);
    EXPECT_EQ(3, a_2.Value().nextstate);
  }
  ArcIter a_0(fst, 0);
  ArcIter a_1(fst, 1);
  EXPECT_EQ(1, a_0.Value().nextstate);
  EXPECT_EQ(2, a_1.Value().nextstate);
}

TEST_F(ExpanderFstTest, NoGcKeepOneExpanderCacheUnpinnedLookups) {
  using Cache = NoGcKeepOneExpanderCache<StdArc>;
  auto expander = std::make_shared<CountingExpand>();
  ExpanderFst<CountingExpand, Cache> fst(expander);
  ExpanderFst<TestExpand> expect(std::make_shared<TestExpand>());
  VectorFst<StdArc> vfst(expect);

  {
    // Pin state 0 so `cache_` becomes non-empty when moving to state 1.
    ArcIterator<StdFst> a_0(fst, 0);
    EXPECT_EQ(expander->expansions(), 1);

    // Consecutive unpinned accesses while `cache_` is non-empty must each
    // reset and expand the requested state rather than returning the prior
    // unpinned state.
    EXPECT_EQ(fst.NumArcs(1), 2);
    EXPECT_EQ(fst.Final(1), StdArc::Weight::Zero());
    EXPECT_EQ(expander->expansions(), 2);

    EXPECT_EQ(fst.NumArcs(2), 2);
    EXPECT_EQ(ArcIterator<StdFst>(fst, 2).Value().nextstate, 3);
    EXPECT_EQ(expander->expansions(), 3);

    EXPECT_EQ(fst.NumArcs(9), 1);
    EXPECT_EQ(fst.Final(9), StdArc::Weight::Zero());
    EXPECT_EQ(expander->expansions(), 4);

    EXPECT_EQ(fst.NumArcs(10), 0);
    EXPECT_EQ(fst.Final(10), StdArc::Weight(1.0f));
    EXPECT_EQ(expander->expansions(), 5);

    EXPECT_TRUE(Equal(fst, vfst));

    // Revisit pinned state 0: should be served from `cache_` without
    // re-expanding, and erased from `cache_` once moved back to `state_`.
    const int expansions_before = expander->expansions();
    EXPECT_EQ(fst.NumArcs(0), 2);
    EXPECT_EQ(expander->expansions(), expansions_before);
  }

  // `a_0` is now destroyed while state 0 is the active `state_` (`ref_count_`
  // drops to 0) and `cache_` is empty. Moving to state 1 and back to state 0
  // must re-expand state 0 cleanly.
  expander->reset_expansions();
  EXPECT_EQ(fst.NumArcs(1), 2);
  EXPECT_EQ(expander->expansions(), 1);
  EXPECT_EQ(fst.NumArcs(0), 2);
  EXPECT_EQ(ArcIterator<StdFst>(fst, 0).Value().nextstate, 1);
  EXPECT_EQ(expander->expansions(), 2);
}

TEST_F(ExpanderFstTest, NoGcKeepOneExpanderCacheCopyAndAssign) {
  using Cache = NoGcKeepOneExpanderCache<StdArc>;
  auto expander = std::make_shared<CountingExpand>();
  ExpanderFst<CountingExpand, Cache> fst(expander);

  // Hold an active ArcIterator on state 0 so `fst`'s active state has
  // `ref_count_ > 0` at the time the cache is copied.
  ArcIterator<StdFst> a_0(fst, 0);
  EXPECT_EQ(expander->expansions(), 1);
  ASSERT_EQ(*fst.GetCache()->state_->MutableRefCount(), 1);

  expander->reset_expansions();
  Cache cache_copy(*fst.GetCache());
  EXPECT_EQ(*fst.GetCache()->state_->MutableRefCount(), 1);
  EXPECT_NE(cache_copy.state_.get(), fst.GetCache()->state_.get());
  EXPECT_EQ(cache_copy.state_id_, 0);
  EXPECT_EQ(*cache_copy.state_->MutableRefCount(), 0);
  EXPECT_TRUE(cache_copy.cache_.empty());

  // Querying state 0 on the copy hits the active cached state without
  // re-expanding, and advancing to state 1 does not stash an orphan entry
  // under `kNoStateId` or `0` in `cache_copy.cache_`.
  EXPECT_EQ(cache_copy.FindOrExpand(*expander, 0)->NumArcs(), 2);
  EXPECT_EQ(expander->expansions(), 0);
  EXPECT_EQ(cache_copy.FindOrExpand(*expander, 1)->NumArcs(), 2);
  EXPECT_EQ(expander->expansions(), 1);
  EXPECT_TRUE(cache_copy.cache_.empty());

  // Copy assignment also preserves `state_id_`, resets `ref_count_`, and
  // clears any previously cached entries.
  expander->reset_expansions();
  cache_copy = *fst.GetCache();
  EXPECT_EQ(*fst.GetCache()->state_->MutableRefCount(), 1);
  EXPECT_NE(cache_copy.state_.get(), fst.GetCache()->state_.get());
  EXPECT_EQ(cache_copy.state_id_, 0);
  EXPECT_EQ(*cache_copy.state_->MutableRefCount(), 0);
  EXPECT_TRUE(cache_copy.cache_.empty());
  EXPECT_EQ(cache_copy.FindOrExpand(*expander, 0)->NumArcs(), 2);
  EXPECT_EQ(expander->expansions(), 0);
}

TEST_F(ExpanderFstTest, ArcIteratorSpecialization) {
  // TODO: Is there a way to check from the test that the correct
  // specializer got picked? Otherwise this test doesn't necessarily test the
  // code it is supposed to test.
  ExpanderFst<TestExpand> fst(std::make_shared<TestExpand>());

  ArcIterator<StdFst> aiter_expect(fst, 3);
  ArcIterator<ExpanderFst<TestExpand>> aiter_test(fst, 3);
  EXPECT_EQ(aiter_test.Done(), aiter_expect.Done());
  EXPECT_EQ(aiter_test.Position(), aiter_expect.Position());
  EXPECT_EQ(aiter_test.Value().nextstate, aiter_expect.Value().nextstate);

  aiter_expect.Next();
  aiter_test.Next();
  EXPECT_EQ(aiter_test.Done(), aiter_expect.Done());
  EXPECT_EQ(aiter_test.Position(), aiter_expect.Position());
  EXPECT_EQ(aiter_test.Value().nextstate, aiter_expect.Value().nextstate);

  aiter_expect.Reset();
  aiter_test.Reset();
  EXPECT_EQ(aiter_test.Done(), aiter_expect.Done());
  EXPECT_EQ(aiter_test.Position(), aiter_expect.Position());
  EXPECT_EQ(aiter_test.Value().nextstate, aiter_expect.Value().nextstate);

  aiter_expect.Seek(1);
  aiter_test.Seek(1);
  EXPECT_EQ(aiter_test.Done(), aiter_expect.Done());
  EXPECT_EQ(aiter_test.Position(), aiter_expect.Position());
  EXPECT_EQ(aiter_test.Value().nextstate, aiter_expect.Value().nextstate);
}

TEST_F(ExpanderFstTest, ArcIteratorIsNotCopyableOrMovable) {
  using Iter = ArcIterator<ExpanderFst<TestExpand>>;
  static_assert(!std::is_copy_constructible_v<Iter>);
  static_assert(!std::is_copy_assignable_v<Iter>);
  static_assert(!std::is_move_constructible_v<Iter>);
  static_assert(!std::is_move_assignable_v<Iter>);
}

TEST_F(ExpanderFstTest, HashExpanderCache) {
  ExpanderFst<TestExpand> expect(std::make_shared<TestExpand>());
  VectorFst<StdArc> vfst(expect);

  ExpanderFst<TestExpand, HashExpanderCache<StdArc>> fst(
      std::make_shared<TestExpand>());
  EXPECT_TRUE(Equal(fst, vfst));  // uncached
  EXPECT_TRUE(Equal(fst, vfst));  // cached
}

TEST_F(ExpanderFstTest, VectorExpanderCacheAssignment) {
  auto expander = std::make_shared<CountingExpand>();
  ExpanderFst<CountingExpand> fst_dense(expander);
  VectorFst<StdArc> vfst_dense(fst_dense);
  expander->reset_expansions();

  VectorExpanderCache<StdArc> sparse_cache;
  sparse_cache.FindOrExpand(*expander, 0);
  sparse_cache.FindOrExpand(*expander, 2);
  expander->reset_expansions();

  // Assign sparse cache to dense fst.
  *fst_dense.GetCache() = sparse_cache;
  fst_dense.GetCache()->FindOrExpand(*expander, 1);
  EXPECT_EQ(expander->expansions(), 1);
}

TEST_F(ExpanderFstTest, HashExpanderCacheAssignment) {
  auto expander = std::make_shared<CountingExpand>();
  ExpanderFst<CountingExpand, HashExpanderCache<StdArc>> fst_dense(expander);
  VectorFst<StdArc> vfst_dense(fst_dense);
  expander->reset_expansions();

  HashExpanderCache<StdArc> sparse_cache;
  sparse_cache.FindOrExpand(*expander, 0);
  sparse_cache.FindOrExpand(*expander, 2);
  expander->reset_expansions();

  // Assign sparse cache to dense fst.
  *fst_dense.GetCache() = sparse_cache;
  fst_dense.GetCache()->FindOrExpand(*expander, 1);
  EXPECT_EQ(expander->expansions(), 1);
}

TEST_F(ExpanderFstTest, WrapCacheStoreTest) {
  ExpanderFst<TestExpand> expect(std::make_shared<TestExpand>());
  VectorFst<StdArc> vfst(expect);

  using Cache = ExpanderCacheStore<HashCacheStore<CacheState<StdArc>>>;
  ExpanderFst<TestExpand, Cache> fst(std::make_shared<TestExpand>());
  ASSERT_EQ(11, CountStates(fst));
  ASSERT_EQ(fst.NumArcs(0), vfst.NumArcs(0));
  ASSERT_EQ(fst.NumInputEpsilons(0), vfst.NumInputEpsilons(0));
  EXPECT_TRUE(Equal(fst, vfst));  // uncached
  EXPECT_TRUE(Equal(fst, vfst));  // cached
}

#if defined(GTEST_HAS_DEATH_TEST) &&                  \
    (!defined(NDEBUG) || ABSL_OPTION_HARDENED == 1 || \
     ABSL_OPTION_HARDENED == 2)
using ExpanderFstDeathTest = ExpanderFstTest;

TEST_F(ExpanderFstDeathTest, ArcIteratorOutOfBoundsValue) {
  ExpanderFst<TestExpand> fst(std::make_shared<TestExpand>());
  EXPECT_DEATH(
      {
        ArcIterator<ExpanderFst<TestExpand>> aiter(fst, 0);
        aiter.Seek(2);
        (void)aiter.Value();
      },
      "");
  // Regression test for int32_t narrowing in Seek(size_t): 1 << 31 previously
  // narrowed to a negative index.
  EXPECT_DEATH(
      {
        ArcIterator<ExpanderFst<TestExpand>> aiter(fst, 0);
        aiter.Seek(size_t{1} << 31);
        (void)aiter.Value();
      },
      "");
}

TEST_F(ExpanderFstDeathTest, VectorExpanderCacheRejectsNegativeStateId) {
  ExpanderFst<TestExpand> fst(std::make_shared<TestExpand>());
  EXPECT_DEATH((void)fst.NumArcs(kNoStateId), "");
}
#endif

}  // namespace fst
