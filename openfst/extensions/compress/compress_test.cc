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
// Unit test for Compress and Decompress functions.

#include "openfst/extensions/compress/compress.h"

#include <cstdint>
#include <functional>
#include <limits>
#include <memory>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "openfst/compat/file_path.h"
#include "gtest/gtest.h"
#include "absl/flags/flag.h"
#include "absl/log/flags.h"
#include "openfst/extensions/compress/elias.h"
#include "openfst/lib/arc.h"
#include "openfst/lib/fst.h"
#include "openfst/lib/isomorphic.h"
#include "openfst/lib/mutable-fst.h"
#include "openfst/lib/properties.h"
#include "openfst/lib/test-properties.h"
#include "openfst/lib/util.h"
#include "openfst/lib/vector-fst.h"

using ::fst::Elias;
using ::fst::LempelZiv;
using ::fst::StdArc;
using ::fst::StdMutableFst;
using ::fst::StdVectorFst;
using ::fst::internal::ExpandLZCode;

using StateId = StdArc::StateId;

namespace fst {
namespace {

class CompressTest : public testing::Test {
 protected:
  void SetUp() override {
    const std::string unweighted_fstname = JoinPath(
        std::string("."),
        "/openfst/extensions/compress/testdata",
        "unweight.fst");
    unweight_fst_.reset(StdVectorFst::Read(unweighted_fstname));

    const std::string weighted_fstname = JoinPath(
        std::string("."),
        "/openfst/extensions/compress/testdata",
        "quantize_weights_input.fst");
    weight_fst_.reset(StdVectorFst::Read(weighted_fstname));
  }

  std::unique_ptr<StdMutableFst> unweight_fst_;
  std::unique_ptr<StdMutableFst> weight_fst_;
};

// Testing if the output after decode and encode is isomorphic to
// the original unweighted fst
TEST_F(CompressTest, UnWeightedDecodeAndEncode) {
  StdVectorFst input_fst(*unweight_fst_);
  StdVectorFst output_fst;
  const std::string unweighted_output =
      JoinPath(::testing::TempDir(), "unweight_output.fstz");
  ASSERT_TRUE(Compress(input_fst, unweighted_output));
  ASSERT_TRUE(Decompress(unweighted_output, &output_fst));
  EXPECT_TRUE(Isomorphic(input_fst, output_fst));
}

// Testing if the output after decode and encode is isomorphic to
// the original weighted fst
TEST_F(CompressTest, WeightedDecodeAndEncode) {
  StdVectorFst input_fst(*weight_fst_);
  StdVectorFst output_fst;
  const std::string weighted_output =
      JoinPath(::testing::TempDir(), "weight_output.fstz");
  ASSERT_TRUE(Compress(input_fst, weighted_output));
  ASSERT_TRUE(Decompress(weighted_output, &output_fst));
  EXPECT_TRUE(Isomorphic(input_fst, output_fst));
}

// Tests LempelZiv compression and ExpandLZCode.
TEST_F(CompressTest, LempelZivOverCharacters) {
  std::vector<char> input = {'a', 'b', 'a', 'b', 'a', 'b', 'b'};
  LempelZiv<int, char, std::less<char>, std::equal_to<char>> lempel_char;
  std::vector<std::pair<int, char>> code;
  std::vector<char> output;

  // Testing LZ compression.
  lempel_char.BatchEncode(input, &code);
  ASSERT_TRUE(lempel_char.BatchDecode(code, &output));
  EXPECT_TRUE(input == output);

  // Testing ExpandLZCode.
  std::vector<std::vector<char>> expanded_code;
  ASSERT_TRUE(ExpandLZCode(code, &expanded_code));
  std::vector<std::vector<char>> expected_expanded_code;
  expected_expanded_code.push_back(std::vector<char>({'a'}));
  expected_expanded_code.push_back(std::vector<char>({'b'}));
  expected_expanded_code.push_back(std::vector<char>({'a', 'b'}));
  expected_expanded_code.push_back(std::vector<char>({'a', 'b', 'b'}));
  EXPECT_TRUE(expanded_code == expected_expanded_code);
}

// Tests Compress on an empty FST.
TEST_F(CompressTest, EmptyFst) {
  StdVectorFst input_fst, output_fst;
  const std::string output_fstname =
      JoinPath(::testing::TempDir(), "empty_output.fstz");
  ASSERT_TRUE(Compress(input_fst, output_fstname));
  ASSERT_TRUE(Decompress(output_fstname, &output_fst));
  EXPECT_TRUE(Isomorphic(input_fst, output_fst));
}

// Tests Elias encoding.
TEST_F(CompressTest, EliasEncode) {
  std::vector<bool> code;
  Elias<int>::GammaEncode(1, &code);
  EXPECT_EQ(code, std::vector<bool>({true}));

  code.clear();
  Elias<int>::GammaEncode(2, &code);
  EXPECT_EQ(code, std::vector<bool>({false, true, false}));

  code.clear();
  Elias<int>::DeltaEncode(0, &code);
  EXPECT_EQ(code, std::vector<bool>({true}));

  code.clear();
  Elias<int>::DeltaEncode(1, &code);
  EXPECT_EQ(code, std::vector<bool>({false, true, false, false}));

  // Tests appending.
  code = {true};
  Elias<int>::DeltaEncode(0, &code);
  std::vector<bool> expected = {true, true};
  EXPECT_EQ(code, expected);
}

// Tests Elias BatchDecode and its iterator exhaustion branches.
TEST_F(CompressTest, EliasBatchDecode) {
  std::vector<bool> input;
  std::vector<int> output;

  // Valid input.
  Elias<int>::DeltaEncode(0, &input);
  Elias<int>::DeltaEncode(1, &input);
  Elias<int>::BatchDecode(input, &output);
  ASSERT_EQ(output.size(), 2);
  EXPECT_EQ(output[0], 0);
  EXPECT_EQ(output[1], 1);

  // Iterator exhaustion branches.

  // 1. Truncated during lead_zeros (Gamma part).
  input = {0, 0};
  output.clear();
  Elias<int>::BatchDecode(input, &output);
  EXPECT_TRUE(output.empty());

  // 2. Truncated right after first 1 of Gamma.
  input = {0, 1};
  output.clear();
  Elias<int>::BatchDecode(input, &output);
  EXPECT_TRUE(output.empty());

  // 3. Truncated during reading Gamma value.
  input = {0, 1, 0};
  output.clear();
  Elias<int>::BatchDecode(input, &output);
  EXPECT_TRUE(output.empty());

  // 4. Truncated during reading Delta remainder.
  // Elias Delta of 4 is {0, 1, 1, 0, 1}
  input = {0, 1, 1, 0};
  output.clear();
  Elias<int>::BatchDecode(input, &output);
  EXPECT_TRUE(output.empty());
}

// Tests Elias BatchDecode when it ends exactly at the end of the input vector.
TEST_F(CompressTest, BatchDecodeExactEnd) {
  std::vector<bool> input;
  std::vector<int> output;

  // Elias Delta of 0 is {true}
  input = {true};
  output.clear();
  Elias<int>::BatchDecode(input, &output);
  ASSERT_EQ(output.size(), 1);
  EXPECT_EQ(output[0], 0);

  // Elias Delta of 2 is {false, true, false, true}
  input = {false, true, false, true};
  output.clear();
  Elias<int>::BatchDecode(input, &output);
  ASSERT_EQ(output.size(), 1);
  EXPECT_EQ(output[0], 2);
}

TEST_F(CompressTest, DecodeProcessedFstFailsOnEmptyInput) {
  Compressor<StdArc> compressor;
  StdVectorFst fst;
  std::vector<StateId> input = {};
  compressor.DecodeProcessedFst(input, &fst, /*unweighted=*/true);
  EXPECT_TRUE(fst.Properties(kError, true) & kError);
}

TEST_F(CompressTest, DecodeProcessedFstFailsOnTruncatedInput) {
  Compressor<StdArc> compressor;
  StdVectorFst fst;
  std::vector<StateId> input = {2};
  compressor.DecodeProcessedFst(input, &fst, /*unweighted=*/true);
  EXPECT_TRUE(fst.Properties(kError, true) & kError);
}

TEST_F(CompressTest, DecodeProcessedFstFailsOnNegativeCounts) {
  Compressor<StdArc> compressor;
  StdVectorFst fst;
  std::vector<StateId> input = {-1};
  compressor.DecodeProcessedFst(input, &fst, /*unweighted=*/true);
  EXPECT_TRUE(fst.Properties(kError, true) & kError);
}

TEST_F(CompressTest, DecodeProcessedFstFailsOnOutOfBoundsArcDestination) {
  Compressor<StdArc> compressor;
  StdVectorFst fst;
  std::vector<StateId> input = {2, 2, 0, 10, 0, 20};
  compressor.DecodeProcessedFst(input, &fst, /*unweighted=*/true);
  EXPECT_TRUE(fst.Properties(kError, true) & kError);
}

TEST_F(CompressTest, DecodeProcessedFstFailsOnOutOfBoundsFinalState) {
  Compressor<StdArc> compressor;
  StdVectorFst fst;
  std::vector<StateId> input = {2, 0, 0, 0, 0, 0, 0, 1, 999};
  compressor.DecodeProcessedFst(input, &fst, /*unweighted=*/true);
  EXPECT_TRUE(fst.Properties(kError, true) & kError);
}

TEST_F(CompressTest, DecodeProcessedFstFailsOnTruncatedArcWeights) {
  Compressor<StdArc> compressor;
  StdVectorFst fst;
  std::vector<StateId> input = {2, 1, 0, 10};
  compressor.DecodeProcessedFst(input, &fst, /*unweighted=*/false);
  EXPECT_TRUE(fst.Properties(kError, true) & kError);
}

TEST_F(CompressTest, DecodeProcessedFstFailsOnTruncatedFinalWeights) {
  Compressor<StdArc> compressor;
  StdVectorFst fst;
  std::vector<StateId> input = {2, 0, 0, 0, 0, 0, 0, 1, 0};
  compressor.DecodeProcessedFst(input, &fst, /*unweighted=*/false);
  EXPECT_TRUE(fst.Properties(kError, true) & kError);
}

TEST_F(CompressTest, LempelZivRejectsSelfReferentialAndInvalidIndices) {
  LempelZiv<int, char, std::less<char>, std::equal_to<char>> lempel_char;
  std::vector<char> output;

  // Dictionary starts with size 1 (entry 0 is default_edge_). Index 1 equals
  // the current dictionary size and would create a self-referential cycle if
  // emplaced before the bounds check.
  const std::vector<std::pair<int, char>> self_ref_code = {{1, 'a'}};
  EXPECT_FALSE(lempel_char.BatchDecode(self_ref_code, &output));

  const std::vector<std::pair<int, char>> neg_code = {{-1, 'a'}};
  EXPECT_FALSE(lempel_char.BatchDecode(neg_code, &output));

  char edge = 0;
  EXPECT_FALSE(lempel_char.SingleDecode(-1, &edge));
  EXPECT_FALSE(lempel_char.SingleDecode(1, &edge));

  std::vector<std::vector<char>> expanded_code;
  EXPECT_FALSE(ExpandLZCode(self_ref_code, &expanded_code));
  EXPECT_FALSE(ExpandLZCode(neg_code, &expanded_code));
}

TEST_F(CompressTest, DecodeProcessedFstFailsOnSelfReferentialLZCode) {
  Compressor<StdArc> compressor;
  StdVectorFst fst;
  // num_states=2, state 0 has 1 new element with dict index 1 (== dict size)
  // and label 10.
  std::vector<StateId> input = {2, 1, 1, 10};
  compressor.DecodeProcessedFst(input, &fst, /*unweighted=*/true);
  EXPECT_TRUE(fst.Properties(kError, true) & kError);
}

TEST_F(CompressTest, ReadWeightRejectsInvalidSizesAndCapsReserve) {
  Compressor<StdArc> compressor;
  std::vector<StdArc::Weight> weights;

  for (const int64_t bad_size :
       {int64_t{-1}, std::numeric_limits<int64_t>::max()}) {
    std::ostringstream ostrm;
    WriteType(ostrm, bad_size);
    std::istringstream istrm(ostrm.str());
    compressor.ReadWeight(istrm, &weights);
    EXPECT_FALSE(istrm);
  }

  // A truncated stream claiming a huge count should cap the upfront reserve to
  // 1 MiB instead of attempting a multi-gigabyte allocation.
  std::ostringstream ostrm;
  const int64_t claimed_size = int64_t{1} << 30;
  WriteType(ostrm, claimed_size);
  StdArc::Weight(1.5f).Write(ostrm);
  std::istringstream istrm(ostrm.str());
  compressor.ReadWeight(istrm, &weights);
  EXPECT_FALSE(istrm);
  EXPECT_EQ(weights.size(), 1);
  EXPECT_LE(weights.capacity(), (1 << 20) / sizeof(StdArc::Weight));
}

TEST_F(CompressTest, DecompressFailsOnTruncatedUnweightedFlagAndWeights) {
  {
    std::ostringstream ostrm;
    ASSERT_TRUE(Compress(*unweight_fst_, ostrm));
    const std::string compressed = ostrm.str();
    ASSERT_GE(compressed.size(), 1);

    // Truncate the trailing 1-byte `unweighted` flag.
    std::istringstream istrm(compressed.substr(0, compressed.size() - 1));
    StdVectorFst output_fst;
    EXPECT_FALSE(Decompress(istrm, "truncated_unweighted", &output_fst));
  }

  {
    std::ostringstream ostrm;
    ASSERT_TRUE(Compress(*weight_fst_, ostrm));
    const std::string compressed = ostrm.str();
    ASSERT_GT(compressed.size(), sizeof(int64_t));

    // Truncate inside the trailing weight tables.
    std::istringstream istrm(
        compressed.substr(0, compressed.size() - sizeof(StdArc::Weight)));
    StdVectorFst output_fst;
    EXPECT_FALSE(Decompress(istrm, "truncated_weights", &output_fst));
  }
}

// Verifies Compress/Decompress and BfsOrder treat a startless non-empty FST as
// empty rather than encoding unreachable states and decoding with Start() == 0.
TEST_F(CompressTest, StartlessNonEmptyFst) {
  StdVectorFst startless;
  const auto s0 = startless.AddState();
  startless.AddState();
  const auto s2 = startless.AddState();
  startless.SetFinal(s2, StdArc::Weight::One());
  startless.AddArc(s0, StdArc(1, 1, StdArc::Weight::One(), s2));
  ASSERT_EQ(startless.Start(), kNoStateId);

  Compressor<StdArc> compressor;
  std::vector<StateId> order;
  compressor.BfsOrder(startless, &order);
  EXPECT_TRUE(order.empty());

  std::ostringstream ostrm;
  ASSERT_TRUE(Compress(startless, ostrm));
  std::istringstream istrm(ostrm.str());
  StdVectorFst output_fst;
  ASSERT_TRUE(Decompress(istrm, "startless", &output_fst));
  EXPECT_EQ(output_fst.NumStates(), 0);
  EXPECT_EQ(output_fst.Start(), kNoStateId);
  EXPECT_TRUE(Isomorphic(StdVectorFst(), output_fst));
}

}  // namespace
}  // namespace fst

int main(int argc, char** argv) {
  absl::SetFlag(&FLAGS_fst_verify_properties, true);
  absl::SetFlag(&FLAGS_fst_error_fatal, false);
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
