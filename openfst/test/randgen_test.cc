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
// Unit test for RandGen.

#include "openfst/lib/randgen.h"

#include <cmath>
#include <cstdint>
#include <limits>
#include <memory>
#include <random>
#include <string>

#include "openfst/compat/file_path.h"
#include "gtest/gtest.h"
#include "absl/flags/flag.h"
#include "openfst/compat/seed_sequences.h"
#include "absl/random/random.h"
#include "openfst/compat/seed_sequences.h"
#include "openfst/lib/arc.h"
#include "openfst/lib/equal.h"
#include "openfst/lib/float-weight.h"
#include "openfst/lib/fst.h"
#include "openfst/lib/properties.h"
#include "openfst/lib/test-properties.h"
#include "openfst/lib/util.h"
#include "openfst/lib/vector-fst.h"
#include "openfst/lib/verify.h"

namespace fst {
namespace {

using Arc = StdArc;

class RandGenTest : public testing::Test {
 protected:
  void SetUp() override {
    const std::string path =
        JoinPath(std::string("."),
                       "openfst/test/testdata/randgen");
    const std::string randgen1_name = JoinPath(path, "r1.fst");
    const std::string randgen2_name = JoinPath(path, "r2.fst");
    const std::string randgen3_name = JoinPath(path, "r3.fst");
    const std::string randgen4_name = JoinPath(path, "r4.fst");

    rfst1_.reset(VectorFst<Arc>::Read(randgen1_name));
    rfst2_.reset(VectorFst<Arc>::Read(randgen2_name));
    rfst3_.reset(VectorFst<Arc>::Read(randgen3_name));
    rfst4_.reset(VectorFst<Arc>::Read(randgen4_name));
  }

  std::unique_ptr<const VectorFst<Arc>> rfst1_;
  std::unique_ptr<const VectorFst<Arc>> rfst2_;
  std::unique_ptr<const VectorFst<Arc>> rfst3_;
  std::unique_ptr<const VectorFst<Arc>> rfst4_;
};

TEST_F(RandGenTest, UniformRandGenEmpty) {
  VectorFst<Arc> empty_fst;

  VectorFst<Arc> path;
  absl::BitGen bit_gen(
      fst::MakeTaggedSeedSeq("EMPTY"));
  RandGen(empty_fst, &path, bit_gen);

  ASSERT_TRUE(Verify(path));
  ASSERT_TRUE(Equal(empty_fst, path));
}

TEST_F(RandGenTest, UniformRandGenNonEmpty) {
  // Note: The seed here must match the seed used in the corresponding
  // Python test (pywrapfst_test.py) and shell test (randgen-main_test.sh).
  std::mt19937_64 bit_gen(2);
  const UniformArcSelector<Arc> uniform_selector;
  const RandGenOptions<UniformArcSelector<Arc>> opts(uniform_selector);

  VectorFst<Arc> path;
  RandGen(*rfst1_, &path, opts, bit_gen);

  ASSERT_TRUE(Verify(path));
  ASSERT_TRUE(Equal(*rfst2_, path));
}

TEST_F(RandGenTest, LogRandGen) {
  VectorFst<Arc> path;

  std::mt19937_64 bit_gen;
  const LogProbArcSelector<Arc> std_selector;
  const RandGenOptions<LogProbArcSelector<Arc>> opts(std_selector);
  RandGen(*rfst1_, &path, opts, bit_gen);
  ASSERT_TRUE(Verify(path));
  ASSERT_TRUE(Equal(*rfst3_, path));
}

TEST_F(RandGenTest, FastLogRandGen) {
  VectorFst<Arc> path;

  std::mt19937_64 bit_gen;
  const FastLogProbArcSelector<Arc> fastlog_selector;
  const RandGenOptions<FastLogProbArcSelector<Arc>> opts(fastlog_selector);
  RandGen(*rfst1_, &path, opts, bit_gen);
  ASSERT_TRUE(Verify(path));
  ASSERT_TRUE(Equal(*rfst3_, path));
}

TEST_F(RandGenTest, WeightedRandGen) {
  VectorFst<Arc> path;

  std::mt19937_64 bit_gen;
  const LogProbArcSelector<Arc> std_selector;
  const RandGenOptions<LogProbArcSelector<Arc>> opts(
      std_selector,
      /*max_length=*/std::numeric_limits<int32_t>::max(),
      /*npath=*/2, /*weighted=*/true);
  RandGen(*rfst1_, &path, opts, bit_gen);
  ASSERT_TRUE(Verify(path));
  ASSERT_TRUE(Equal(*rfst4_, path));
}

template <typename Selector>
class RandGenLogTest : public testing::Test {};

using RandGenLogTestTypes =
    testing::Types<LogProbArcSelector<Arc>, FastLogProbArcSelector<Arc>>;
TYPED_TEST_SUITE(RandGenLogTest, RandGenLogTestTypes);

TYPED_TEST(RandGenLogTest, HighWeights) {
  auto create_fst = [](float weight) {
    VectorFst<Arc> fst;
    while (fst.NumStates() < 3) fst.AddState();
    fst.SetStart(0);
    fst.SetFinal(2);
    fst.AddArc(0, Arc(1, 1, weight, 1));
    fst.AddArc(1, Arc(2, 2, weight, 2));
    return fst;
  };

  VectorFst<Arc> path;
  absl::BitGen bit_gen(fst::MakeTaggedSeedSeq(
      "HIGH_WEIGHTS"));
  const TypeParam fastlog_selector;
  const RandGenOptions<TypeParam> opts(fastlog_selector);
  RandGen(create_fst(1000.0f), &path, opts, bit_gen);
  ASSERT_TRUE(Verify(path));
  ASSERT_TRUE(Equal(create_fst(0.0f), path));
}

// Sampling a linear acceptor N times sends every path through its only final
// state, so the output final weight does not depend on the random draws: it is
// -log(N / N) = 0 if the total weight is removed and -log(N) otherwise. Checks
// that a safe copy of RandGenFst keeps `remove_total_weight`.
TEST(RandGenFstTest, CopyPreservesRemoveTotalWeight) {
  using Selector = UniformArcSelector<Arc>;
  using Sampler = ArcSampler<Arc, Selector>;
  using RandFst = RandGenFst<Arc, Arc, Sampler>;
  constexpr int32_t kNumPaths = 10;

  VectorFst<Arc> fst;
  fst.AddStates(2);
  fst.SetStart(0);
  fst.SetFinal(1);
  fst.AddArc(0, Arc(1, 1, 1));

  for (const bool remove_total_weight : {false, true}) {
    SCOPED_TRACE(::testing::Message()
                 << "remove_total_weight=" << remove_total_weight);
    const auto expected = remove_total_weight
                              ? Arc::Weight::One()
                              : Arc::Weight(-std::log(kNumPaths));
    std::mt19937_64 bit_gen;
    const RandGenFstOptions<Sampler> opts(
        CacheOptions(), new Sampler(fst, Selector()), kNumPaths,
        /*weighted=*/true, remove_total_weight);
    const RandFst rfst(fst, opts, bit_gen);
    // Copies before anything is expanded so the copy expands on its own.
    const std::unique_ptr<const RandFst> copy(rfst.Copy(/*safe=*/true));
    for (const Fst<Arc>* f : {static_cast<const Fst<Arc>*>(copy.get()),
                              static_cast<const Fst<Arc>*>(&rfst)}) {
      const VectorFst<Arc> expanded(*f);
      int num_final = 0;
      for (StateIterator<VectorFst<Arc>> siter(expanded); !siter.Done();
           siter.Next()) {
        const auto weight = expanded.Final(siter.Value());
        if (weight == Arc::Weight::Zero()) continue;
        ++num_final;
        EXPECT_TRUE(ApproxEqual(weight, expected))
            << "got " << weight << ", expected " << expected;
      }
      EXPECT_EQ(num_final, 1);
    }
  }
}

// When `weighted` is false, RandGenFst redirects sampled final weights to a
// super-final state via (0, 0) epsilon arcs (at sample position `narcs`). Those
// (0, 0) arcs must be emitted before sampled regular arcs (0 <= pos < narcs) so
// that kILabelSorted and kOLabelSorted are preserved from a label-sorted input.
TEST(RandGenFstTest, UnweightedPropertiesConsistentWithComputed) {
  using Selector = UniformArcSelector<Arc>;
  using Sampler = ArcSampler<Arc, Selector>;
  using RandFst = RandGenFst<Arc, Arc, Sampler>;

  VectorFst<Arc> fst;
  fst.AddStates(2);
  fst.SetStart(0);
  fst.SetFinal(0);
  fst.SetFinal(1);
  fst.AddArc(0, Arc(1, 1, 1));
  ASSERT_EQ(fst.Properties(kILabelSorted | kOLabelSorted, /*test=*/true),
            kILabelSorted | kOLabelSorted);

  std::mt19937_64 bit_gen(1);
  const RandGenFstOptions<Sampler> opts(
      CacheOptions(), new Sampler(fst, Selector()), /*npath=*/20,
      /*weighted=*/false);
  const RandFst rfst(fst, opts, bit_gen);

  const uint64_t stored = rfst.Properties(kFstProperties, /*test=*/false);
  EXPECT_EQ(stored & (kILabelSorted | kOLabelSorted),
            kILabelSorted | kOLabelSorted);

  // State 0 samples both the super-final (0, 0) transition and the (1, 1) arc;
  // the (0, 0) transitions must precede (1, 1).
  ArcIterator<RandFst> aiter(rfst, rfst.Start());
  ASSERT_FALSE(aiter.Done());
  EXPECT_EQ(aiter.Value().ilabel, 0);
  EXPECT_EQ(aiter.Value().olabel, 0);

  uint64_t known = 0;
  const uint64_t computed =
      internal::ComputeProperties(rfst, kFstProperties, &known);
  EXPECT_EQ(computed & (kILabelSorted | kOLabelSorted),
            kILabelSorted | kOLabelSorted);
  EXPECT_TRUE(internal::CompatProperties(stored, computed));
  EXPECT_TRUE(Verify(rfst));
}

TEST(RandGenFstTest, WeightedNonConvertibleWeightSetsError) {
  absl::SetFlag(&FLAGS_fst_error_fatal, false);

  VectorFst<MinMaxArc> fst;
  fst.AddStates(2);
  fst.SetStart(0);
  fst.SetFinal(1, MinMaxArc::Weight::One());
  fst.AddArc(0, MinMaxArc(1, 1, MinMaxArc::Weight(2.0f), 1));

  std::mt19937_64 bit_gen(1);
  const UniformArcSelector<MinMaxArc> selector;

  // Unweighted RandGen works without WeightConvert<Log64Weight, MinMaxWeight>.
  VectorFst<MinMaxArc> unweighted;
  RandGen(fst, &unweighted,
          RandGenOptions<UniformArcSelector<MinMaxArc>>(
              selector, /*max_length=*/std::numeric_limits<int32_t>::max(),
              /*npath=*/1, /*weighted=*/false),
          bit_gen);
  EXPECT_EQ(unweighted.Properties(kError, /*test=*/false), 0);

  // Weighted RandGen reports kError when Log64Weight -> Weight is unsupported.
  VectorFst<MinMaxArc> weighted;
  RandGen(fst, &weighted,
          RandGenOptions<UniformArcSelector<MinMaxArc>>(
              selector, /*max_length=*/std::numeric_limits<int32_t>::max(),
              /*npath=*/1, /*weighted=*/true),
          bit_gen);
  EXPECT_EQ(weighted.Properties(kError, /*test=*/false), kError);
}

}  // namespace
}  // namespace fst
