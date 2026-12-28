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

#include "openfst/extensions/ngram/ngram-fst.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <ios>
#include <limits>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "openfst/compat/file_path.h"
#include "gmock/gmock.h"
#include "gtest/gtest.h"
#include "absl/base/no_destructor.h"
#include "absl/base/options.h"
#include "absl/flags/flag.h"
#include "absl/flags/reflection.h"
#include "absl/log/die_if_null.h"
#include "absl/types/span.h"
#include "openfst/extensions/ngram/bitmap-index.h"
#include "openfst/lib/arc-map.h"
#include "openfst/lib/arc.h"
#include "openfst/lib/arcsort.h"
#include "openfst/lib/equal.h"
#include "openfst/lib/file-util.h"
#include "openfst/lib/float-weight.h"
#include "openfst/lib/fst.h"
#include "openfst/lib/matcher.h"
#include "openfst/lib/mutable-fst.h"
#include "openfst/lib/power-weight.h"
#include "openfst/lib/properties.h"
#include "openfst/lib/statesort.h"
#include "openfst/lib/util.h"
#include "openfst/lib/vector-fst.h"

ABSL_FLAG(std::string, fst_file, "", "Fst file to use for tests");

namespace fst {

static std::string Testfile() {
  if (absl::GetFlag(FLAGS_fst_file).empty()) {
    return JoinPath(
        std::string("."),
        "openfst/extensions/ngram/testdata/earnest.mod");
  }
  return absl::GetFlag(FLAGS_fst_file);
}

TEST(NGramFstTest, EmptyFst) {
  const NGramFst<StdArc> fst;
  EXPECT_EQ(fst::kNoStateId, fst.Start());
  EXPECT_EQ(0, fst.NumStates());
}

TEST(NGramFstDeathTest, FailsOnEmptyFst) {
  const absl::FlagSaver fs;
  absl::SetFlag(&FLAGS_fst_error_fatal, false);
  const VectorFst<StdArc> fst;
  NGramFst<StdArc> ngram_fst(fst);
  EXPECT_TRUE(ngram_fst.Properties(kError, true));
}

TEST(NGramFstTest, TestNGramFst) {
  std::unique_ptr<StdMutableFst> fst(StdMutableFst::Read(Testfile()));
  std::vector<StdArc::StateId> order;
  NGramFst<StdArc> loudsfst(*fst, &order);
  StateSort(fst.get(), order);
  EXPECT_TRUE(Equal(*fst, loudsfst));
}

TEST(NGramFstTest, GetStatesEmptyContext) {
  std::unique_ptr<const StdFst> fst(StdFst::Read(Testfile()));
  NGramFst<StdArc> loudsfst(*fst);
  std::vector<StdArc::StateId> states = {42, 43};
  loudsfst.GetStates({}, &states);
  EXPECT_EQ(states, std::vector<StdArc::StateId>{0});
}

// For every state s with context c = GetContext(s) (oldest word first),
// GetStates(c) consumes c from newest to oldest word, returning the states for
// each increasingly long suffix of c and ending at s. The i-th returned state
// must be the state whose context is the last i words of c.
TEST(NGramFstTest, GetStatesRoundTrip) {
  std::unique_ptr<const StdFst> fst(StdFst::Read(Testfile()));
  ASSERT_NE(fst, nullptr);
  const NGramFst<StdArc> loudsfst(*fst);
  const StdArc::Label unknown_label = std::numeric_limits<int>::max();
  std::vector<StdArc::StateId> states;
  for (StdArc::StateId s = 0; s < loudsfst.NumStates(); ++s) {
    SCOPED_TRACE(::testing::Message() << "state=" << s);
    const std::vector<StdArc::Label> context = loudsfst.GetContext(s);
    loudsfst.GetStates(context, &states);
    ASSERT_EQ(states.size(), context.size() + 1);
    EXPECT_EQ(states.back(), s);
    for (size_t i = 0; i < states.size(); ++i) {
      const std::vector<StdArc::Label> suffix(context.end() - i, context.end());
      EXPECT_EQ(loudsfst.GetContext(states[i]), suffix) << "i=" << i;
    }
    // An unknown older word stops the walk at s.
    std::vector<StdArc::Label> longer = context;
    longer.insert(longer.begin(), unknown_label);
    loudsfst.GetStates(longer, &states);
    EXPECT_EQ(states.back(), s);
  }
  // An unknown newest word yields only the unigram state.
  loudsfst.GetStates({1, unknown_label}, &states);
  EXPECT_EQ(states, std::vector<StdArc::StateId>{0});
}

struct CustomArc {
  typedef int16_t Label;
  typedef TropicalWeightTpl<double> Weight;
  typedef int StateId;

  CustomArc(Label i, Label o, Weight w, StateId s)
      : ilabel(i), olabel(o), weight(w), nextstate(s) {}
  CustomArc() = default;
  static const std::string& Type() {
    static const absl::NoDestructor<std::string> type("CustomArc");
    return *type;
  }
  Label ilabel;
  Label olabel;
  Weight weight;
  StateId nextstate;
};

struct Mapper {
  typedef StdArc FromArc;
  typedef CustomArc ToArc;

  ToArc operator()(const FromArc& arc) const {
    return ToArc(arc.ilabel, arc.olabel, ToArc::Weight(arc.weight.Value()),
                 arc.nextstate);
  }

  MapFinalAction FinalAction() const { return MAP_NO_SUPERFINAL; }

  MapSymbolsAction InputSymbolsAction() const { return MAP_COPY_SYMBOLS; }

  MapSymbolsAction OutputSymbolsAction() const { return MAP_COPY_SYMBOLS; }

  uint64_t Properties(uint64_t props) const { return props; }
};

TEST(NGramFstTest, TestNGramFstWithCustomArc) {
  std::unique_ptr<const StdFst> fst(StdFst::Read(Testfile()));
  VectorFst<CustomArc> cfst;
  ArcMap(*fst, &cfst, Mapper());

  std::vector<CustomArc::StateId> order;
  NGramFst<CustomArc> loudsfst(cfst, &order);
  StateSort(&cfst, order);
  EXPECT_TRUE(Equal(cfst, loudsfst, 5000.0f));
}

TEST(NGramFstTest, NGramFstIO) {
  std::unique_ptr<const StdFst> fst(StdFst::Read(Testfile()));
  NGramFst<StdArc> loudsfst(*fst);

  std::string source = JoinPath(::testing::TempDir(), "loudslm.fst");
  loudsfst.Write(source);
  std::unique_ptr<const NGramFst<StdArc>> readloudsfst(
      NGramFst<StdArc>::Read(source));
  EXPECT_TRUE(Equal(loudsfst, *readloudsfst));
}

TEST(NGramFstTest, NGramFstAlignedIO) {
  std::unique_ptr<const StdFst> fst(StdFst::Read(Testfile()));
  NGramFst<StdArc> loudsfst(*fst);
  std::string source = JoinPath(::testing::TempDir(), "loudslm.fst");
  {
    // Create in local frame so that file is closed before reading.
    file::FileOutStream file(source, std::ios_base::out | std::ios::binary);
    FstWriteOptions opts;
    opts.align = true;
    loudsfst.Write(file, opts);
  }
  std::unique_ptr<const NGramFst<StdArc>> readloudsfst(
      ABSL_DIE_IF_NULL(NGramFst<StdArc>::Read(source)));
  EXPECT_TRUE(Equal(loudsfst, *readloudsfst));
}

TEST(NGramFstTest, NGramMatcher) {
  std::unique_ptr<StdMutableFst> fst(StdMutableFst::Read(Testfile()));
  std::vector<StdArc::StateId> order;
  NGramFst<StdArc> loudsfst(*fst, &order);
  StateSort(fst.get(), order);
  std::unique_ptr<MatcherBase<StdArc>> matcher(
      loudsfst.InitMatcher(MATCH_INPUT));
  for (StateIterator<StdFst> siter(*fst); !siter.Done(); siter.Next()) {
    if (siter.Value() > 10) break;
    matcher->SetState(siter.Value());
    // There should always be the loop arc.
    ASSERT_TRUE(matcher->Find(0));
    EXPECT_EQ(matcher->Value().ilabel, kNoLabel);
    EXPECT_EQ(matcher->Value().olabel, 0);
    EXPECT_EQ(matcher->Value().weight, StdArc::Weight::One());
    EXPECT_EQ(matcher->Value().nextstate, siter.Value());
    for (ArcIterator<StdFst> aiter(*fst, siter.Value()); !aiter.Done();
         aiter.Next()) {
      if (aiter.Value().ilabel == 0) {
        ASSERT_FALSE(matcher->Done());
        matcher->Next();
      } else {
        ASSERT_TRUE(matcher->Find(aiter.Value().ilabel));
      }
      EXPECT_THAT(
          matcher->Value(),
          ::testing::FieldsAre(aiter.Value().ilabel, aiter.Value().olabel,
                               aiter.Value().weight, aiter.Value().nextstate));
      matcher->Next();
      ASSERT_TRUE(matcher->Done());
    }
  }
}

TEST(NGramFstTest, NGramMatcherBackoff) {
  std::unique_ptr<StdMutableFst> fst(StdMutableFst::Read(Testfile()));
  std::vector<StdArc::StateId> order;
  NGramFst<StdArc> loudsfst(*fst, &order);
  StateSort(fst.get(), order);
  ArcSort(fst.get(), StdILabelCompare());
  SortedMatcher<StdFst> base_matcher(*fst, MATCH_INPUT);
  NGramFstMatcher<StdArc> matcher(loudsfst, MATCH_INPUT);

  matcher.SetState(1);
  matcher.Find(1);

  // Match on backoff arc to unigram state.
  for (StateIterator<StdFst> siter(*fst); !siter.Done(); siter.Next()) {
    base_matcher.SetState(siter.Value());
    matcher.SetState(siter.Value());
    base_matcher.Find(-1);
    matcher.Find(-1);
    EXPECT_EQ(base_matcher.Done(), matcher.Done());
    if (!base_matcher.Done()) {
      EXPECT_EQ(base_matcher.Value().ilabel, matcher.Value().ilabel);
      EXPECT_EQ(base_matcher.Value().weight, matcher.Value().weight);
      EXPECT_EQ(base_matcher.Value().nextstate, matcher.Value().nextstate);
      base_matcher.Next();
      matcher.Next();
      EXPECT_EQ(base_matcher.Done(), matcher.Done());
    }
  }
}

// Checks that the NGramFstMatcher agrees with a SortedMatcher on the source
// FST for every state, for all labels on the state's arcs (exercising
// Transition and SetInstContext), for epsilon and kNoLabel (the implicit loop
// and the backoff arc), and for a sample of other labels, including labels
// outside the vocabulary.
TEST(NGramFstTest, NGramMatcherMatchesSortedMatcher) {
  std::unique_ptr<StdMutableFst> fst(StdMutableFst::Read(Testfile()));
  ASSERT_NE(fst, nullptr);
  std::vector<StdArc::StateId> order;
  NGramFst<StdArc> loudsfst(*fst, &order);
  StateSort(fst.get(), order);
  ArcSort(fst.get(), StdILabelCompare());
  SortedMatcher<StdFst> expected(*fst, MATCH_INPUT);
  NGramFstMatcher<StdArc> actual(loudsfst, MATCH_INPUT);

  StdArc::Label max_label = 0;
  for (StateIterator<StdFst> siter(*fst); !siter.Done(); siter.Next()) {
    for (ArcIterator<StdFst> aiter(*fst, siter.Value()); !aiter.Done();
         aiter.Next()) {
      max_label = std::max(max_label, aiter.Value().ilabel);
    }
  }
  ASSERT_GT(max_label, 0);

  int64_t num_matches = 0;
  for (StateIterator<StdFst> siter(*fst); !siter.Done(); siter.Next()) {
    const StdArc::StateId s = siter.Value();
    std::vector<StdArc::Label> labels = {kNoLabel, 0, max_label + 1,
                                         max_label + 2,
                                         std::numeric_limits<int>::max()};
    for (ArcIterator<StdFst> aiter(*fst, s); !aiter.Done(); aiter.Next()) {
      labels.push_back(aiter.Value().ilabel);
    }
    for (StdArc::Label label = 1; label <= max_label; label += 101) {
      labels.push_back(label);
    }
    expected.SetState(s);
    actual.SetState(s);
    for (const StdArc::Label label : labels) {
      SCOPED_TRACE(::testing::Message() << "state=" << s << " label=" << label);
      ASSERT_EQ(expected.Find(label), actual.Find(label));
      for (; !expected.Done(); expected.Next(), actual.Next()) {
        ASSERT_FALSE(actual.Done());
        EXPECT_THAT(actual.Value(),
                    ::testing::FieldsAre(
                        expected.Value().ilabel, expected.Value().olabel,
                        expected.Value().weight, expected.Value().nextstate));
        ++num_matches;
      }
      ASSERT_TRUE(actual.Done());
    }
  }
  EXPECT_GT(num_matches, fst->NumStates());
}

TEST(NGramFstTest, ReadFailsOnLargeSize) {
  FstHeader hdr;
  hdr.SetFstType("ngram");
  hdr.SetArcType(StdArc::Type());
  hdr.SetVersion(4);
  std::ostringstream ostrm;
  hdr.Write(ostrm, "");
  const uint64_t large_size = std::numeric_limits<uint64_t>::max();
  const uint64_t zero = 0;
  ostrm.write(reinterpret_cast<const char*>(&large_size), sizeof(large_size));
  ostrm.write(reinterpret_cast<const char*>(&zero), sizeof(zero));
  ostrm.write(reinterpret_cast<const char*>(&zero), sizeof(zero));
  std::string in_data = ostrm.str();
  std::istringstream istrm(in_data);
  EXPECT_EQ(NGramFst<StdArc>::Read(istrm, FstReadOptions()), nullptr);
}

TEST(NGramFstTest, ReadFailsWhenNumFinalExceedsNumStates) {
  FstHeader hdr;
  hdr.SetFstType("ngram");
  hdr.SetArcType(StdArc::Type());
  hdr.SetVersion(4);
  std::ostringstream ostrm;
  hdr.Write(ostrm, "");
  const uint64_t num_states = 1;
  const uint64_t num_futures = 0;
  const uint64_t num_final = 2;
  ostrm.write(reinterpret_cast<const char*>(&num_states), sizeof(num_states));
  ostrm.write(reinterpret_cast<const char*>(&num_futures), sizeof(num_futures));
  ostrm.write(reinterpret_cast<const char*>(&num_final), sizeof(num_final));
  std::string in_data = ostrm.str();
  std::istringstream istrm(in_data);
  EXPECT_EQ(NGramFst<StdArc>::Read(istrm, FstReadOptions()), nullptr);
}

TEST(NGramFstTest, ReadFailsWhenStorageCalculationOverflows) {
  using LargeWeight = PowerWeight<TropicalWeight, 16>;
  using LargeArc = ArcTpl<LargeWeight>;
  FstHeader hdr;
  hdr.SetFstType("ngram");
  hdr.SetArcType(LargeArc::Type());
  hdr.SetVersion(4);
  std::ostringstream ostrm;
  hdr.Write(ostrm, "");
  // Choose values <= kMaxStates that cause 64-bit wrap-around in Storage()
  // so that the calculated size is 0 (< offset == 24), triggering overflow.
  const uint64_t num_states = (1ULL << 58) - 1;  // kMaxStates
  const uint64_t num_futures = 0;
  const uint64_t num_final = (1ULL << 58) - (1ULL << 54) - (1ULL << 51) - 2;
  ostrm.write(reinterpret_cast<const char*>(&num_states), sizeof(num_states));
  ostrm.write(reinterpret_cast<const char*>(&num_futures), sizeof(num_futures));
  ostrm.write(reinterpret_cast<const char*>(&num_final), sizeof(num_final));
  std::string in_data = ostrm.str();
  std::istringstream istrm(in_data);
  EXPECT_EQ(NGramFst<LargeArc>::Read(istrm, FstReadOptions()), nullptr);
}

TEST(NGramFstImplTest, StorageTest) {
  EXPECT_EQ(internal::NGramFstImpl<StdArc>::Storage(2, 2, 2), 100);
  EXPECT_EQ(internal::NGramFstImpl<StdArc>::Storage(3, 2, 2), 108);
  EXPECT_EQ(internal::NGramFstImpl<StdArc>::Storage(2, 3, 2), 108);
  EXPECT_EQ(internal::NGramFstImpl<StdArc>::Storage(2, 2, 3), 104);
}

TEST(NGramFstImplTest, StorageReturnsZeroOnInvalidOrOverflow) {
  const uint64_t max_u64 = std::numeric_limits<uint64_t>::max();
  EXPECT_EQ(internal::NGramFstImpl<StdArc>::Storage(max_u64, max_u64, max_u64),
            0);
  EXPECT_EQ(internal::NGramFstImpl<StdArc>::Storage(0, 0, 0), 0);
  EXPECT_EQ(internal::NGramFstImpl<StdArc>::Storage(max_u64, 1, 1), 0);
  EXPECT_EQ(internal::NGramFstImpl<StdArc>::Storage(1, max_u64, 1), 0);
  EXPECT_EQ(internal::NGramFstImpl<StdArc>::Storage(1, 1, max_u64), 0);
}

TEST(NGramFstTest, GetDataAndSpanConstructorRoundTrip) {
  std::unique_ptr<const StdFst> fst(StdFst::Read(Testfile()));
  ASSERT_NE(fst, nullptr);
  const NGramFst<StdArc> loudsfst(*fst);

  const absl::Span<const char> data_span = loudsfst.GetData();
  size_t raw_size = 0;
  const char* raw_ptr = loudsfst.GetData(&raw_size);
  EXPECT_EQ(data_span.data(), raw_ptr);
  EXPECT_EQ(data_span.size(), raw_size);
  EXPECT_EQ(data_span.size(), loudsfst.StorageSize());

  const NGramFst<StdArc> from_span(data_span);
  EXPECT_FALSE(from_span.Properties(kError, true));
  EXPECT_TRUE(Equal(loudsfst, from_span));

  const NGramFst<StdArc> from_ptr(raw_ptr);
  EXPECT_FALSE(from_ptr.Properties(kError, true));
  EXPECT_TRUE(Equal(loudsfst, from_ptr));
}

TEST(NGramFstTest, SpanConstructorRejectsTruncatedAndMalformedData) {
  const absl::FlagSaver fs;
  absl::SetFlag(&FLAGS_fst_error_fatal, false);

  // Empty and header-truncated buffers.
  const NGramFst<StdArc> from_empty(absl::Span<const char>{});
  EXPECT_TRUE(from_empty.Properties(kError, true));
  EXPECT_EQ(from_empty.NumStates(), 0);
  EXPECT_EQ(from_empty.Start(), kNoStateId);
  EXPECT_TRUE(from_empty.GetData().empty());

  const NGramFst<StdArc> from_null(static_cast<const char*>(nullptr));
  EXPECT_TRUE(from_null.Properties(kError, true));
  EXPECT_EQ(from_null.NumStates(), 0);

  // Payload-truncated valid data.
  std::unique_ptr<const StdFst> fst(StdFst::Read(Testfile()));
  ASSERT_NE(fst, nullptr);
  const NGramFst<StdArc> loudsfst(*fst);
  const absl::Span<const char> full_data = loudsfst.GetData();
  ASSERT_GT(full_data.size(), 24);
  const NGramFst<StdArc> truncated(full_data.first(full_data.size() - 1));
  EXPECT_TRUE(truncated.Properties(kError, true));
  EXPECT_EQ(truncated.NumStates(), 0);
  EXPECT_EQ(truncated.Start(), kNoStateId);
  EXPECT_TRUE(truncated.GetData().empty());

  // Misaligned buffer.
  std::vector<char> unaligned(full_data.size() + 1);
  std::copy(full_data.begin(), full_data.end(), unaligned.begin() + 1);
  const NGramFst<StdArc> misaligned(
      absl::MakeConstSpan(unaligned.data() + 1, full_data.size()));
  EXPECT_TRUE(misaligned.Properties(kError, true));
  EXPECT_EQ(misaligned.NumStates(), 0);
  EXPECT_TRUE(misaligned.GetData().empty());

  // Valid size and alignment, zeroed bitmaps (malformed context root).
  std::vector<uint64_t> malformed_words((full_data.size() + 7) / 8, 0);
  char* malformed = reinterpret_cast<char*>(malformed_words.data());
  std::copy(full_data.begin(), full_data.begin() + 3 * sizeof(uint64_t),
            malformed);
  const NGramFst<StdArc> bad_root(
      absl::MakeConstSpan(malformed, full_data.size()));
  EXPECT_TRUE(bad_root.Properties(kError, true));
  EXPECT_EQ(bad_root.NumStates(), 0);
  EXPECT_EQ(bad_root.Start(), kNoStateId);
  EXPECT_TRUE(bad_root.GetData().empty());

  // Non-zero trailing padding bit in the context bitmap is rejected.
  {
    std::vector<uint64_t> padded_words((full_data.size() + 7) / 8, 0);
    std::memcpy(padded_words.data(), full_data.data(), full_data.size());
    const uint64_t num_states = loudsfst.NumStates();
    const size_t context_bits = num_states * 2 + 1;
    const size_t context_words_count = BitmapIndex::StorageSize(context_bits);
    if (context_bits % BitmapIndex::kStorageBitSize != 0) {
      padded_words[3 + context_words_count - 1] |=
          uint64_t{1} << (context_bits % BitmapIndex::kStorageBitSize);
      const NGramFst<StdArc> bad_padding(absl::MakeConstSpan(
          reinterpret_cast<const char*>(padded_words.data()),
          full_data.size()));
      EXPECT_TRUE(bad_padding.Properties(kError, true));
      EXPECT_EQ(bad_padding.NumStates(), 0);
    }
  }

  // Read() also rejects malformed bitmaps (returns nullptr) and oversized
  // counts exceeding BitmapIndex's 32-bit limit.
  {
    FstHeader hdr;
    hdr.SetFstType("ngram");
    hdr.SetArcType(StdArc::Type());
    hdr.SetVersion(4);
    std::ostringstream ostrm;
    hdr.Write(ostrm, "");
    ostrm.write(malformed, full_data.size());
    std::istringstream istrm(ostrm.str());
    EXPECT_EQ(NGramFst<StdArc>::Read(istrm, FstReadOptions()), nullptr);
  }
  {
    FstHeader hdr;
    hdr.SetFstType("ngram");
    hdr.SetArcType(StdArc::Type());
    hdr.SetVersion(4);
    std::ostringstream ostrm;
    hdr.Write(ostrm, "");
    const uint64_t too_many_states = uint64_t{1} << 31;
    const uint64_t zero = 0;
    ostrm.write(reinterpret_cast<const char*>(&too_many_states),
                sizeof(too_many_states));
    ostrm.write(reinterpret_cast<const char*>(&zero), sizeof(zero));
    ostrm.write(reinterpret_cast<const char*>(&zero), sizeof(zero));
    std::istringstream istrm(ostrm.str());
    EXPECT_EQ(NGramFst<StdArc>::Read(istrm, FstReadOptions()), nullptr);
  }
}

TEST(NGramFstTest, StorageRejectsInvalidAndOverflowingCounts) {
  EXPECT_EQ(NGramFst<StdArc>::Impl::Storage(0, 0, 0), 0);
  EXPECT_EQ(NGramFst<StdArc>::Impl::Storage(uint64_t{1} << 60, 0, 0), 0);
  if constexpr (sizeof(size_t) == 4) {
    // 2^30 states overflows 32-bit size_t in label/weight arrays even though
    // 2 * num_states + 1 < 2^32.
    EXPECT_EQ(NGramFst<StdArc>::Impl::Storage(uint64_t{1} << 30, 0, 0), 0);
  }
  struct LargeWeight {
    uint64_t words[8];
  };
  struct LargeWeightArc {
    using Label = int32_t;
    using StateId = int32_t;
    using Weight = LargeWeight;
  };
  constexpr uint64_t kMaxStates = std::numeric_limits<uint64_t>::max() / 64;
  EXPECT_EQ(internal::NGramFstImpl<LargeWeightArc>::Storage(kMaxStates, 0, 0),
            0);
}

TEST(NGramFstTest, GetStatesOnEmptyFstWithNonEmptyContext) {
  const NGramFst<StdArc> empty;
  std::vector<StdArc::StateId> states;
  empty.GetStates({1, 2}, &states);
  EXPECT_EQ(states, std::vector<StdArc::StateId>{0});
}

#if defined(GTEST_HAS_DEATH_TEST) &&                  \
    (!defined(NDEBUG) || ABSL_OPTION_HARDENED == 1 || \
     ABSL_OPTION_HARDENED == 2)
TEST(NGramFstDeathTest, OutOfBoundsStateAndIteratorAccess) {
  std::unique_ptr<const StdFst> fst(StdFst::Read(Testfile()));
  ASSERT_NE(fst, nullptr);
  const NGramFst<StdArc> loudsfst(*fst);
  const StdArc::StateId nstates = loudsfst.NumStates();

  EXPECT_DEATH((void)loudsfst.Final(kNoStateId), "");
  EXPECT_DEATH((void)loudsfst.Final(nstates), "");
  EXPECT_DEATH((void)loudsfst.NumArcs(kNoStateId), "");
  EXPECT_DEATH((void)loudsfst.NumArcs(nstates), "");
  EXPECT_DEATH((void)loudsfst.NumInputEpsilons(kNoStateId), "");
  EXPECT_DEATH((void)loudsfst.NumInputEpsilons(nstates), "");

  EXPECT_DEATH((ArcIterator<NGramFst<StdArc>>(loudsfst, kNoStateId)), "");
  EXPECT_DEATH((ArcIterator<NGramFst<StdArc>>(loudsfst, nstates)), "");

  EXPECT_DEATH(
      {
        ArcIterator<NGramFst<StdArc>> aiter(loudsfst, 0);
        while (!aiter.Done()) aiter.Next();
        (void)aiter.Value();
      },
      "");
  EXPECT_DEATH(
      {
        StateIterator<NGramFst<StdArc>> siter(loudsfst);
        while (!siter.Done()) siter.Next();
        (void)siter.Value();
      },
      "");
  EXPECT_DEATH(
      {
        NGramFstMatcher<StdArc> matcher(loudsfst, MATCH_INPUT);
        matcher.SetState(kNoStateId);
      },
      "");
  EXPECT_DEATH(
      {
        NGramFstMatcher<StdArc> matcher(loudsfst, MATCH_INPUT);
        matcher.SetState(nstates);
      },
      "");
  EXPECT_DEATH(
      {
        NGramFstMatcher<StdArc> matcher(loudsfst, MATCH_INPUT);
        (void)matcher.Find(1);
      },
      "");
}
#endif

}  // namespace fst
