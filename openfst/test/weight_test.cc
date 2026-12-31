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
// Regression test for FST weights.

#include "openfst/lib/weight.h"

#include <cstddef>
#include <cstdint>
#include <limits>
#include <sstream>
#include <type_traits>
#include <utility>
#include <vector>

#include "gmock/gmock.h"
#include "gtest/gtest.h"
#include "absl/flags/flag.h"
#include "absl/flags/reflection.h"
#include "absl/log/flags.h"
#include "openfst/compat/seed_sequences.h"
#include "absl/random/bit_gen_ref.h"
#include "absl/random/random.h"
#include "absl/strings/str_cat.h"
#include "openfst/lib/expectation-weight.h"
#include "openfst/lib/float-weight.h"
#include "openfst/lib/lexicographic-weight.h"
#include "openfst/lib/pair-weight.h"
#include "openfst/lib/power-weight.h"
#include "openfst/lib/product-weight.h"
#include "openfst/lib/set-weight.h"
#include "openfst/lib/signed-log-weight.h"
#include "openfst/lib/sparse-power-weight.h"
#include "openfst/lib/sparse-tuple-weight.h"
#include "openfst/lib/string-weight.h"
#include "openfst/lib/tuple-weight.h"
#include "openfst/lib/union-weight.h"
#include "openfst/lib/util.h"
#include "openfst/test/weight-tester.h"

ABSL_FLAG(int32_t, repeat, 10000, "number of test repetitions");

namespace fst {
namespace {

template <class T>
void TestTemplatedWeights(absl::BitGenRef bit_gen, int repeat) {
  WeightGenerate<TropicalWeightTpl<T>> tropical_generate;
  WeightTester<TropicalWeightTpl<T>> tropical_tester(tropical_generate);
  tropical_tester.Test(bit_gen, repeat);

  WeightGenerate<LogWeightTpl<T>> log_generate;
  WeightTester<LogWeightTpl<T>> log_tester(log_generate);
  log_tester.Test(bit_gen, repeat);

  WeightGenerate<RealWeightTpl<T>> real_generate;
  WeightTester<RealWeightTpl<T>> real_tester(real_generate);
  real_tester.Test(bit_gen, repeat);

  WeightGenerate<MinMaxWeightTpl<T>> minmax_generate(true);
  WeightTester<MinMaxWeightTpl<T>> minmax_tester(minmax_generate);
  minmax_tester.Test(bit_gen, repeat);

  WeightGenerate<SignedLogWeightTpl<T>> signedlog_generate(true);
  WeightTester<SignedLogWeightTpl<T>> signedlog_tester(signedlog_generate);
  signedlog_tester.Test(bit_gen, repeat);
}

template <class Weight>
void TestAdder(int n) {
  Weight sum = Weight::Zero();
  Adder<Weight> adder;
  for (int i = 0; i < n; ++i) {
    sum = Plus(sum, Weight::One());
    adder.Add(Weight::One());
  }
  EXPECT_TRUE(ApproxEqual(sum, adder.Sum()));

  // Adding NoWeight onto a finite sum (and adding onto NoWeight) propagates
  // non-membership without tripping internal DCHECKs.
  EXPECT_FALSE(adder.Add(Weight::NoWeight()).Member());
  EXPECT_FALSE(adder.Add(Weight::One()).Member());
}

template <class Weight>
void TestSignedAdder(int n) {
  Weight sum = Weight::Zero();
  Adder<Weight> adder;
  const Weight minus_one = Minus(Weight::Zero(), Weight::One());
  for (int i = 0; i < n; ++i) {
    if (i < n / 4 || i > 3 * n / 4) {
      sum = Plus(sum, Weight::One());
      adder.Add(Weight::One());
    } else {
      sum = Minus(sum, Weight::One());
      adder.Add(minus_one);
    }
  }
  EXPECT_TRUE(ApproxEqual(sum, adder.Sum()));
}

// +inf is a member of the real semiring, but NoWeight (NaN) and -inf are not.
// Adding either of them to +inf, in either order, must yield a non-member as
// `Plus` does, while adding a finite weight to +inf saturates at +inf.
template <class Weight>
void TestRealAdderInfinity() {
  using Limits = FloatLimits<typename Weight::ValueType>;
  const Weight inf(Limits::PosInfinity());
  ASSERT_TRUE(inf.Member());
  for (const Weight& bad :
       {Weight::NoWeight(), Weight(Limits::NegInfinity())}) {
    EXPECT_FALSE(Plus(inf, bad).Member());
    Adder<Weight> inf_first(inf);
    EXPECT_FALSE(inf_first.Add(bad).Member());
    Adder<Weight> bad_first(bad);
    EXPECT_FALSE(bad_first.Add(inf).Member());
  }
  Adder<Weight> adder(inf);
  EXPECT_EQ(adder.Add(Weight::One()), inf);
}

template <typename Weight1, typename Weight2>
void TestWeightConversion(Weight1 w1) {
  // Tests round-trp conversion.
  const WeightConvert<Weight2, Weight1> to_w1_;
  const WeightConvert<Weight1, Weight2> to_w2_;
  Weight2 w2 = to_w2_(w1);
  Weight1 nw1 = to_w1_(w2);
  EXPECT_EQ(w1, nw1);
}

template <typename FromWeight, typename ToWeight>
void TestWeightCopy(FromWeight w) {
  // Test copy constructor.
  const ToWeight to_copied(w);
  const FromWeight roundtrip_copied(to_copied);
  EXPECT_EQ(w, roundtrip_copied);

  // Test copy assign.
  ToWeight to_copy_assigned;
  to_copy_assigned = w;
  EXPECT_EQ(to_copied, to_copy_assigned);

  FromWeight roundtrip_copy_assigned;
  roundtrip_copy_assigned = to_copy_assigned;
  EXPECT_EQ(w, roundtrip_copy_assigned);
}

template <typename FromWeight, typename ToWeight>
void TestWeightMove(FromWeight w) {
  // Assume FromWeight -> FromWeight copy works.
  const FromWeight orig(w);
  ToWeight to_moved(std::move(w));
  const FromWeight roundtrip_moved(std::move(to_moved));
  EXPECT_EQ(orig, roundtrip_moved);

  // Test move assign.
  w = orig;
  ToWeight to_move_assigned;
  to_move_assigned = std::move(w);
  FromWeight roundtrip_move_assigned;
  roundtrip_move_assigned = std::move(to_move_assigned);
  EXPECT_EQ(orig, roundtrip_move_assigned);
}

template <class Weight>
void TestWeightConstructorsFromScalar() {
  // Only test a few of the operations; assumes they are implemented with the
  // same pattern.
  EXPECT_EQ(Weight(2.0f), Weight(2.0f));
  EXPECT_EQ(Weight(2.0f), Weight(2.0));
  EXPECT_EQ(2.0f, Weight(2.0f).Value());
  EXPECT_EQ(2.0, Weight(2.0).Value());
}

template <class Weight>
void TestZeroAnnihilates() {
  EXPECT_EQ(Weight::Zero(), Times(Weight::Zero(), Weight(3.0f)));
  EXPECT_EQ(Weight::Zero(), Times(Weight::Zero(), Weight(3.0)));
  EXPECT_EQ(Weight::Zero(), Times(Weight(3.0), Weight::Zero()));
}

template <class Weight>
void TestZeroIsAdditiveIdentity() {
  EXPECT_EQ(Weight(3.0), Plus(Weight::Zero(), Weight(3.0f)));
  EXPECT_EQ(Weight(3.0), Plus(Weight::Zero(), Weight(3.0)));
  EXPECT_EQ(Weight(3.0), Plus(Weight(3.0), Weight::Zero()));
}

void TestPowerWeightGetSetValue() {
  PowerWeight<LogWeight, 3> w;
  // LogWeight has unspecified initial value, so don't check it.
  w.SetValue(0, LogWeight(2));
  w.SetValue(1, LogWeight(3));
  EXPECT_EQ(LogWeight(2), w.Value(0));
  EXPECT_EQ(LogWeight(3), w.Value(1));
}

void TestSparsePowerWeightGetSetValue() {
  const LogWeight default_value(17);
  SparsePowerWeight<LogWeight> w;
  w.SetDefaultValue(default_value);

  // All gets should be the default.
  EXPECT_EQ(default_value, w.Value(0));
  EXPECT_EQ(default_value, w.Value(100));

  // First set should fill first_.
  w.SetValue(10, LogWeight(10));
  EXPECT_EQ(LogWeight(10), w.Value(10));
  w.SetValue(10, LogWeight(20));
  EXPECT_EQ(LogWeight(20), w.Value(10));

  // Add a smaller index.
  w.SetValue(5, LogWeight(5));
  EXPECT_EQ(LogWeight(5), w.Value(5));
  EXPECT_EQ(LogWeight(20), w.Value(10));

  // Add some larger indices.
  w.SetValue(30, LogWeight(30));
  EXPECT_EQ(LogWeight(5), w.Value(5));
  EXPECT_EQ(LogWeight(20), w.Value(10));
  EXPECT_EQ(LogWeight(30), w.Value(30));

  w.SetValue(29, LogWeight(29));
  EXPECT_EQ(LogWeight(5), w.Value(5));
  EXPECT_EQ(LogWeight(20), w.Value(10));
  EXPECT_EQ(LogWeight(29), w.Value(29));
  EXPECT_EQ(LogWeight(30), w.Value(30));

  w.SetValue(31, LogWeight(31));
  EXPECT_EQ(LogWeight(5), w.Value(5));
  EXPECT_EQ(LogWeight(20), w.Value(10));
  EXPECT_EQ(LogWeight(29), w.Value(29));
  EXPECT_EQ(LogWeight(30), w.Value(30));
  EXPECT_EQ(LogWeight(31), w.Value(31));

  // Replace a value.
  w.SetValue(30, LogWeight(60));
  EXPECT_EQ(LogWeight(60), w.Value(30));

  // Replace a value with the default.
  EXPECT_EQ(5, w.Size());
  w.SetValue(30, default_value);
  EXPECT_EQ(default_value, w.Value(30));
  EXPECT_EQ(4, w.Size());

  // Replace lowest index by the default value.
  w.SetValue(5, default_value);
  EXPECT_EQ(default_value, w.Value(5));
  EXPECT_EQ(3, w.Size());

  // Clear out everything.
  w.SetValue(31, default_value);
  w.SetValue(29, default_value);
  w.SetValue(10, default_value);
  EXPECT_EQ(0, w.Size());

  EXPECT_EQ(default_value, w.Value(5));
  EXPECT_EQ(default_value, w.Value(10));
  EXPECT_EQ(default_value, w.Value(29));
  EXPECT_EQ(default_value, w.Value(30));
  EXPECT_EQ(default_value, w.Value(31));
}

// If this test fails, it is possible that x == x will not
// hold for FloatWeight, breaking NaturalLess and probably more.
// To trigger these failures, use g++ -O -m32 -mno-sse.
template <class T>
bool FloatEqualityIsReflexive(T m) {
  // The idea here is that x is spilled to memory, but
  // y remains in an 80-bit register with extra precision,
  // causing it to compare unequal to x.
  volatile T x = 1.111;
  x *= m;

  T y = 1.111;
  y *= m;

  return x == y;
}

void TestFloatEqualityIsReflexive() {
  // Use a volatile test_value to avoid excessive inlining / optimization
  // breaking what we're trying to test.
  volatile double test_value = 1.1;
  EXPECT_TRUE(FloatEqualityIsReflexive(static_cast<float>(test_value)));
  EXPECT_TRUE(FloatEqualityIsReflexive(test_value));
}

void TestStringWeightRead() {
  using Weight = StringWeight<int>;
  const absl::FlagSaver fs;
  absl::SetFlag(&FLAGS_fst_error_fatal, false);

  // Test unreasonable size values: negative size.
  {
    std::stringstream strm;
    int32_t size = -1;
    strm.write(reinterpret_cast<const char*>(&size), sizeof(size));
    Weight w;
    w.Read(strm);
    EXPECT_EQ(0, w.Size());
  }

  // Test truncated read case.
  {
    std::stringstream strm;
    int32_t size = 10;
    strm.write(reinterpret_cast<const char*>(&size), sizeof(size));
    // No labels provided.
    Weight w;
    w.Read(strm);
    EXPECT_EQ(0, w.Size());
  }
}

TEST(WeightTest, RunTest) {
  const absl::FlagSaver fs;
  absl::BitGen bit_gen(
      fst::MakeTaggedSeedSeq("WEIGHT_TEST"));
  TestTemplatedWeights<float>(bit_gen, absl::GetFlag(FLAGS_repeat));
  TestTemplatedWeights<double>(bit_gen, absl::GetFlag(FLAGS_repeat));
  absl::SetFlag(&FLAGS_fst_weight_parentheses, "()");
  TestTemplatedWeights<float>(bit_gen, absl::GetFlag(FLAGS_repeat));
  TestTemplatedWeights<double>(bit_gen, absl::GetFlag(FLAGS_repeat));
  absl::SetFlag(&FLAGS_fst_weight_parentheses, "");

  // Makes sure type names for templated weights are consistent.
  EXPECT_EQ(TropicalWeight::Type(), "tropical");
  EXPECT_NE(TropicalWeightTpl<double>::Type(),
            TropicalWeightTpl<float>::Type());
  EXPECT_EQ(LogWeight::Type(), "log");
  EXPECT_NE(LogWeightTpl<double>::Type(), LogWeightTpl<float>::Type());
  EXPECT_EQ(RealWeight::Type(), "real");
  EXPECT_NE(RealWeightTpl<double>::Type(), RealWeightTpl<float>::Type());
  TropicalWeightTpl<double> w(2.0L);
  TropicalWeight tw(2.0F);
  EXPECT_EQ(w.Value(), tw.Value());

  TestAdder<TropicalWeight>(1000);
  TestAdder<LogWeight>(1000);
  TestAdder<Log64Weight>(1000);
  TestAdder<RealWeight>(1000);
  TestSignedAdder<SignedLogWeight>(1000);

  TestWeightConstructorsFromScalar<TropicalWeight>();
  TestWeightConstructorsFromScalar<LogWeight>();
  TestWeightConstructorsFromScalar<RealWeight>();
  TestWeightConstructorsFromScalar<MinMaxWeight>();

  TestZeroAnnihilates<TropicalWeight>();
  TestZeroAnnihilates<LogWeight>();
  TestZeroAnnihilates<RealWeight>();
  TestZeroAnnihilates<MinMaxWeight>();

  TestZeroIsAdditiveIdentity<TropicalWeight>();
  TestZeroIsAdditiveIdentity<LogWeight>();
  TestZeroIsAdditiveIdentity<RealWeight>();
  TestZeroIsAdditiveIdentity<MinMaxWeight>();

  TestWeightConversion<TropicalWeight, LogWeight>(TropicalWeight(2.0));

  using LeftStringWeight = StringWeight<int>;
  WeightGenerate<LeftStringWeight> left_string_generate;
  WeightTester<LeftStringWeight> left_string_tester(left_string_generate);
  left_string_tester.Test(bit_gen, absl::GetFlag(FLAGS_repeat));

  using RightStringWeight = StringWeight<int, STRING_RIGHT>;
  WeightGenerate<RightStringWeight> right_string_generate;
  WeightTester<RightStringWeight> right_string_tester(right_string_generate);
  right_string_tester.Test(bit_gen, absl::GetFlag(FLAGS_repeat));

  TestStringWeightRead();

  // STRING_RESTRICT not tested since it requires equal strings,
  // so would fail.

  using IUSetWeight = SetWeight<int, SET_INTERSECT_UNION>;
  WeightGenerate<IUSetWeight> iu_set_generate;
  WeightTester<IUSetWeight> iu_set_tester(iu_set_generate);
  iu_set_tester.Test(bit_gen, absl::GetFlag(FLAGS_repeat));

  using UISetWeight = SetWeight<int, SET_UNION_INTERSECT>;
  WeightGenerate<UISetWeight> ui_set_generate;
  WeightTester<UISetWeight> ui_set_tester(ui_set_generate);
  ui_set_tester.Test(bit_gen, absl::GetFlag(FLAGS_repeat));

  // SET_INTERSECT_UNION_RESTRICT not tested since it requires equal sets,
  // so would fail.

  using BoolSetWeight = SetWeight<int, SET_BOOLEAN>;
  WeightGenerate<BoolSetWeight> bool_set_generate;
  WeightTester<BoolSetWeight> bool_set_tester(bool_set_generate);
  bool_set_tester.Test(bit_gen, absl::GetFlag(FLAGS_repeat));

  TestWeightConversion<IUSetWeight, UISetWeight>(iu_set_generate(bit_gen));

  TestWeightCopy<IUSetWeight, UISetWeight>(iu_set_generate(bit_gen));
  TestWeightCopy<IUSetWeight, BoolSetWeight>(iu_set_generate(bit_gen));
  TestWeightCopy<UISetWeight, IUSetWeight>(ui_set_generate(bit_gen));
  TestWeightCopy<UISetWeight, BoolSetWeight>(ui_set_generate(bit_gen));
  TestWeightCopy<BoolSetWeight, IUSetWeight>(bool_set_generate(bit_gen));
  TestWeightCopy<BoolSetWeight, UISetWeight>(bool_set_generate(bit_gen));

  TestWeightMove<IUSetWeight, UISetWeight>(iu_set_generate(bit_gen));
  TestWeightMove<IUSetWeight, BoolSetWeight>(iu_set_generate(bit_gen));
  TestWeightMove<UISetWeight, IUSetWeight>(ui_set_generate(bit_gen));
  TestWeightMove<UISetWeight, BoolSetWeight>(ui_set_generate(bit_gen));
  TestWeightMove<BoolSetWeight, IUSetWeight>(bool_set_generate(bit_gen));
  TestWeightMove<BoolSetWeight, UISetWeight>(bool_set_generate(bit_gen));

  // COMPOSITE WEIGHTS AND TESTERS - DEFINITIONS

  using TropicalGallicWeight = GallicWeight<int, TropicalWeight>;
  WeightGenerate<TropicalGallicWeight> tropical_gallic_generate(true);
  WeightTester<TropicalGallicWeight> tropical_gallic_tester(
      tropical_gallic_generate);

  using TropicalGenGallicWeight = GallicWeight<int, TropicalWeight, GALLIC>;
  WeightGenerate<TropicalGenGallicWeight> tropical_gen_gallic_generate(false);
  WeightTester<TropicalGenGallicWeight> tropical_gen_gallic_tester(
      tropical_gen_gallic_generate);

  using TropicalProductWeight = ProductWeight<TropicalWeight, TropicalWeight>;
  WeightGenerate<TropicalProductWeight> tropical_product_generate;
  WeightTester<TropicalProductWeight> tropical_product_tester(
      tropical_product_generate);

  using TropicalLexicographicWeight =
      LexicographicWeight<TropicalWeight, TropicalWeight>;
  WeightGenerate<TropicalLexicographicWeight> tropical_lexicographic_generate;
  WeightTester<TropicalLexicographicWeight> tropical_lexicographic_tester(
      tropical_lexicographic_generate);

  using TropicalCubeWeight = PowerWeight<TropicalWeight, 3>;
  WeightGenerate<TropicalCubeWeight> tropical_cube_generate;
  WeightTester<TropicalCubeWeight> tropical_cube_tester(tropical_cube_generate);

  using FirstNestedProductWeight =
      ProductWeight<TropicalProductWeight, TropicalWeight>;
  WeightGenerate<FirstNestedProductWeight> first_nested_product_generate;
  WeightTester<FirstNestedProductWeight> first_nested_product_tester(
      first_nested_product_generate);

  using SecondNestedProductWeight =
      ProductWeight<TropicalWeight, TropicalProductWeight>;
  WeightGenerate<SecondNestedProductWeight> second_nested_product_generate;
  WeightTester<SecondNestedProductWeight> second_nested_product_tester(
      second_nested_product_generate);

  using NestedProductCubeWeight = PowerWeight<FirstNestedProductWeight, 3>;
  WeightGenerate<NestedProductCubeWeight> nested_product_cube_generate;
  WeightTester<NestedProductCubeWeight> nested_product_cube_tester(
      nested_product_cube_generate);

  using SparseNestedProductCubeWeight =
      SparsePowerWeight<NestedProductCubeWeight, size_t>;
  WeightGenerate<SparseNestedProductCubeWeight>
      sparse_nested_product_cube_generate;
  WeightTester<SparseNestedProductCubeWeight> sparse_nested_product_cube_tester(
      sparse_nested_product_cube_generate);

  using LogSparsePowerWeight = SparsePowerWeight<LogWeight, size_t>;
  WeightGenerate<LogSparsePowerWeight> log_sparse_power_generate;
  WeightTester<LogSparsePowerWeight> log_sparse_power_tester(
      log_sparse_power_generate);

  using LogLogExpectationWeight = ExpectationWeight<LogWeight, LogWeight>;
  WeightGenerate<LogLogExpectationWeight> log_log_expectation_generate;
  WeightTester<LogLogExpectationWeight> log_log_expectation_tester(
      log_log_expectation_generate);

  using RealRealExpectationWeight = ExpectationWeight<RealWeight, RealWeight>;
  WeightGenerate<RealRealExpectationWeight> real_real_expectation_generate;
  WeightTester<RealRealExpectationWeight> real_real_expectation_tester(
      real_real_expectation_generate);

  using LogLogSparseExpectationWeight =
      ExpectationWeight<LogWeight, LogSparsePowerWeight>;
  WeightGenerate<LogLogSparseExpectationWeight>
      log_log_sparse_expectation_generate;
  WeightTester<LogLogSparseExpectationWeight> log_log_sparse_expectation_tester(
      log_log_sparse_expectation_generate);

  struct UnionWeightOptions {
    // These are used, but getting a `-Wunused-local-typedef` false-positive.
    // Suppress with `[[maybe_unused]]`.
    using Compare [[maybe_unused]] = NaturalLess<TropicalWeight>;
    using ReverseOptions [[maybe_unused]] = UnionWeightOptions;

    struct Merge {
      TropicalWeight operator()(const TropicalWeight& w1,
                                const TropicalWeight& w2) const {
        return w1;
      }
    };
  };

  using TropicalUnionWeight = UnionWeight<TropicalWeight, UnionWeightOptions>;
  WeightGenerate<TropicalUnionWeight> tropical_union_generate;
  WeightTester<TropicalUnionWeight> tropical_union_tester(
      tropical_union_generate);

  // COMPOSITE WEIGHTS AND TESTERS - TESTING

  // Tests composite weight I/O with parentheses.
  absl::SetFlag(&FLAGS_fst_weight_parentheses, "()");

  // Unnested composite.
  tropical_gallic_tester.Test(bit_gen, absl::GetFlag(FLAGS_repeat));
  tropical_gen_gallic_tester.Test(bit_gen, absl::GetFlag(FLAGS_repeat));
  tropical_product_tester.Test(bit_gen, absl::GetFlag(FLAGS_repeat));
  tropical_lexicographic_tester.Test(bit_gen, absl::GetFlag(FLAGS_repeat));
  tropical_cube_tester.Test(bit_gen, absl::GetFlag(FLAGS_repeat));
  log_sparse_power_tester.Test(bit_gen, absl::GetFlag(FLAGS_repeat));
  log_log_expectation_tester.Test(bit_gen, absl::GetFlag(FLAGS_repeat));
  real_real_expectation_tester.Test(bit_gen, absl::GetFlag(FLAGS_repeat));
  tropical_union_tester.Test(bit_gen, absl::GetFlag(FLAGS_repeat));

  // Nested composite.
  first_nested_product_tester.Test(bit_gen, absl::GetFlag(FLAGS_repeat));
  second_nested_product_tester.Test(bit_gen, absl::GetFlag(FLAGS_repeat));
  nested_product_cube_tester.Test(bit_gen, absl::GetFlag(FLAGS_repeat));
  sparse_nested_product_cube_tester.Test(bit_gen, absl::GetFlag(FLAGS_repeat));
  log_log_sparse_expectation_tester.Test(bit_gen, absl::GetFlag(FLAGS_repeat));

  // ... and tests composite weight I/O without parentheses.
  absl::SetFlag(&FLAGS_fst_weight_parentheses, "");

  // Unnested composite.
  tropical_gallic_tester.Test(bit_gen, absl::GetFlag(FLAGS_repeat));
  tropical_product_tester.Test(bit_gen, absl::GetFlag(FLAGS_repeat));
  tropical_lexicographic_tester.Test(bit_gen, absl::GetFlag(FLAGS_repeat));
  tropical_cube_tester.Test(bit_gen, absl::GetFlag(FLAGS_repeat));
  log_sparse_power_tester.Test(bit_gen, absl::GetFlag(FLAGS_repeat));
  log_log_expectation_tester.Test(bit_gen, absl::GetFlag(FLAGS_repeat));
  tropical_union_tester.Test(bit_gen, absl::GetFlag(FLAGS_repeat));

  // Nested composite.
  second_nested_product_tester.Test(bit_gen, absl::GetFlag(FLAGS_repeat));
  log_log_sparse_expectation_tester.Test(bit_gen, absl::GetFlag(FLAGS_repeat));

  TestPowerWeightGetSetValue();
  TestSparsePowerWeightGetSetValue();

  TestFloatEqualityIsReflexive();
}

TEST(WeightReadTest, ReadNegativeSizeFails) {
  const absl::FlagSaver fs;
  absl::SetFlag(&FLAGS_fst_error_fatal, false);
  std::ostringstream os;
  constexpr int32_t bad_size = -5;
  WriteType(os, bad_size);
  std::string data = os.str();

  {
    StringWeight<int> w;
    std::istringstream is(data);
    w.Read(is);
    EXPECT_TRUE(is.fail());
  }
  {
    SetWeight<int, SET_INTERSECT_UNION> w;
    std::istringstream is(data);
    w.Read(is);
    EXPECT_TRUE(is.fail());
  }
  {
    struct Options {
      using Compare = NaturalLess<TropicalWeight>;
      using ReverseOptions = Options;
      struct Merge {
        TropicalWeight operator()(const TropicalWeight& w1,
                                  const TropicalWeight& w2) const {
          return w1;
        }
      };
    };
    UnionWeight<TropicalWeight, Options> w;
    std::istringstream is(data);
    w.Read(is);
    EXPECT_TRUE(is.fail());
  }
}

TEST(WeightReadTest, ReadOversizedSizeFails) {
  const absl::FlagSaver fs;
  absl::SetFlag(&FLAGS_fst_error_fatal, false);
  std::ostringstream os;
  // Minimum 4 bytes per label/weight.
  constexpr int32_t bad_size = (std::numeric_limits<int32_t>::max() / 4) + 1;
  WriteType(os, bad_size);
  std::string data = os.str();

  {
    StringWeight<int> w;
    std::istringstream is(data);
    w.Read(is);
    EXPECT_TRUE(is.fail());
  }
  {
    SetWeight<int, SET_INTERSECT_UNION> w;
    std::istringstream is(data);
    w.Read(is);
    EXPECT_TRUE(is.fail());
  }
  {
    struct Options {
      using Compare = NaturalLess<TropicalWeight>;
      using ReverseOptions = Options;
      struct Merge {
        TropicalWeight operator()(const TropicalWeight& w1,
                                  const TropicalWeight& w2) const {
          return w1;
        }
      };
    };
    UnionWeight<TropicalWeight, Options> w;
    std::istringstream is(data);
    w.Read(is);
    EXPECT_TRUE(is.fail());
  }
}

TEST(CompositeWeightTest, SpanInStreamCompositeWeightReader) {
  const std::string input = "1.5,2.5";
  SpanInStream is(input);
  CompositeWeightReader reader(is, ',', {0, 0});
  reader.ReadBegin();
  TropicalWeight w1;
  EXPECT_TRUE(reader.ReadElement(&w1));
  EXPECT_TRUE(ApproxEqual(w1, TropicalWeight(1.5f)));
  TropicalWeight w2;
  EXPECT_FALSE(reader.ReadElement(&w2, /*last=*/true));
  EXPECT_TRUE(ApproxEqual(w2, TropicalWeight(2.5f)));
  reader.ReadEnd();
  EXPECT_FALSE(is.fail());
}

TEST(CompositeWeightTest, PairWeightStreamRead) {
  const PairWeight<TropicalWeight, TropicalWeight> pw(TropicalWeight(1.5f),
                                                      TropicalWeight(2.5f));
  std::ostringstream os;
  os << pw;
  const std::string serialized = os.str();
  PairWeight<TropicalWeight, TropicalWeight> read_pw;
  SpanInStream is(serialized);
  is >> read_pw;
  EXPECT_FALSE(is.fail());
  EXPECT_EQ(pw, read_pw);
}

TEST(CompositeWeightTest, UnionWeightStreamRead) {
  struct Options {
    using Compare [[maybe_unused]] = NaturalLess<TropicalWeight>;
    using ReverseOptions [[maybe_unused]] = Options;
    struct Merge {
      TropicalWeight operator()(const TropicalWeight& w1,
                                const TropicalWeight& w2) const {
        return w1;
      }
    };
  };
  using UW = UnionWeight<TropicalWeight, Options>;
  UW uw;
  uw.PushBack(TropicalWeight(1.0f), /*srt=*/true);
  uw.PushBack(TropicalWeight(2.0f), /*srt=*/true);
  std::ostringstream os;
  os << uw;

  const std::string serialized = os.str();
  UW read_uw;
  SpanInStream is(serialized);
  is >> read_uw;
  EXPECT_FALSE(is.fail());
  EXPECT_EQ(uw, read_uw);

  UW zero_uw;
  SpanInStream is_zero("EmptySet");
  is_zero >> zero_uw;
  EXPECT_FALSE(is_zero.fail());
  EXPECT_EQ(zero_uw, UW::Zero());

  UW bad_uw;
  SpanInStream is_bad("BadSet");
  is_bad >> bad_uw;
  EXPECT_FALSE(is_bad.fail());
  EXPECT_FALSE(bad_uw.Member());
  std::ostringstream os_bad;
  os_bad << bad_uw;
  EXPECT_EQ(os_bad.str(), "BadSet");
}

// Malformed elements are rejected by `CompositeWeightReader::ReadElement`,
// which sets badbit on the stream; each composite `operator>>` then stops
// before storing the unparsed element.
TEST(CompositeWeightTest, StreamReadInvalidInput) {
  const absl::FlagSaver fs;
  absl::SetFlag(&FLAGS_fst_error_fatal, false);

  using PW = PairWeight<TropicalWeight, TropicalWeight>;
  for (absl::string_view input : {
           "1.5,abc",  // Malformed second element.
           "abc,1.5",  // Malformed first element.
           "1.5",      // Missing second element.
       }) {
    PW pw;
    SpanInStream is(input);
    is >> pw;
    EXPECT_TRUE(is.bad()) << "input=" << input;
    EXPECT_FALSE(StrToWeight<PW>(input).Member()) << "input=" << input;
  }

  using TW = TupleWeight<TropicalWeight, 3>;
  for (absl::string_view input : {
           "1.0,abc,3.0",  // Malformed middle element.
           "1.0,2.0,abc",  // Malformed last element.
           "1.0,2.0",      // Missing last element.
       }) {
    TW tw;
    SpanInStream is(input);
    is >> tw;
    EXPECT_TRUE(is.bad()) << "input=" << input;
  }

  using STW = SparseTupleWeight<TropicalWeight, int>;
  for (absl::string_view input : {
           "abc,1,2.0",      // Malformed default value.
           "0.0,abc,2.0",    // Malformed key.
           "0.0,12abc,2.0",  // Key with trailing characters.
           "0.0,1",          // Key without a value.
           "0.0,1,abc",      // Malformed value.
       }) {
    STW stw;
    SpanInStream is(input);
    is >> stw;
    EXPECT_TRUE(is.bad()) << "input=" << input;
  }

  struct Options {
    using Compare [[maybe_unused]] = NaturalLess<TropicalWeight>;
    using ReverseOptions [[maybe_unused]] = Options;
    struct Merge {
      TropicalWeight operator()(const TropicalWeight& w1,
                                const TropicalWeight& w2) const {
        return w1;
      }
    };
  };
  using UW = UnionWeight<TropicalWeight, Options>;
  for (absl::string_view input : {
           "abc,2.0",  // Malformed first element.
           "1.0,abc",  // Malformed last element.
       }) {
    UW uw;
    SpanInStream is(input);
    is >> uw;
    // Errors on the internal element stream are propagated as badbit.
    EXPECT_TRUE(is.bad()) << "input=" << input;
    EXPECT_FALSE(StrToWeight<UW>(input).Member()) << "input=" << input;
  }
  {
    // Empty input: reading the token itself fails (failbit only).
    UW uw;
    SpanInStream is("");
    is >> uw;
    EXPECT_TRUE(is.fail());
    EXPECT_FALSE(is.bad());
    EXPECT_FALSE(StrToWeight<UW>("").Member());
  }
}

// Exercises both early returns after reading a `SparseTupleWeight` key: a
// malformed key (badbit already set by the reader) and a well-formed key with
// no paired value (badbit set by `operator>>` itself).
TEST(CompositeWeightTest, SparseTupleWeightStreamReadKeyWithoutValue) {
  using STW = SparseTupleWeight<TropicalWeight, int>;

  {
    STW stw;
    SpanInStream is("0.0,1,2.0");
    is >> stw;
    EXPECT_FALSE(is.fail());
    EXPECT_EQ(stw.DefaultValue(), TropicalWeight(0.0));
    EXPECT_EQ(stw.Value(1), TropicalWeight(2.0));
  }

  const absl::FlagSaver fs;
  absl::SetFlag(&FLAGS_fst_error_fatal, false);
  for (absl::string_view input : {
           "0.0,1",          // Only key without a value.
           "0.0,1,2.0,3",    // Key without a value after a valid pair.
           "0.0,abc,2.0",    // Malformed key.
           "0.0,1,2.0,abc",  // Malformed key after a valid pair.
       }) {
    STW stw;
    SpanInStream is(input);
    is >> stw;
    EXPECT_TRUE(is.bad()) << "input=" << input;
  }
}

TEST(SetWeightTest, MultiElementVectorOperations) {
  SetWeight<int> sw;
  sw.PushBack(1);
  sw.PushBack(3);
  sw.PushBack(5);
  EXPECT_EQ(sw.Size(), 3);
  EXPECT_EQ(sw.Back(), 5);

  std::vector<int> extracted;
  for (SetWeightIterator<SetWeight<int>> it(sw); !it.Done(); it.Next()) {
    extracted.push_back(it.Value());
  }
  EXPECT_THAT(extracted, ::testing::ElementsAre(1, 3, 5));

  SetWeight<int> copy_sw = sw;
  EXPECT_EQ(copy_sw, sw);
}

TEST(UnionWeightTest, MultiElementVectorOperationsAndSort) {
  struct Options {
    using Compare [[maybe_unused]] = NaturalLess<TropicalWeight>;
    using ReverseOptions [[maybe_unused]] = Options;
    struct Merge {
      TropicalWeight operator()(const TropicalWeight& w1,
                                const TropicalWeight& w2) const {
        return w1;
      }
    };
  };
  using UW = UnionWeight<TropicalWeight, Options>;
  UW uw;
  uw.PushBack(TropicalWeight(5.0f), /*srt=*/false);
  uw.PushBack(TropicalWeight(1.0f), /*srt=*/false);
  uw.PushBack(TropicalWeight(3.0f), /*srt=*/false);
  uw.Sort();

  std::vector<float> values;
  for (UnionWeightIterator<TropicalWeight, Options> it(uw); !it.Done();
       it.Next()) {
    values.push_back(it.Value().Value());
  }
  EXPECT_THAT(values, ::testing::ElementsAre(1.0f, 3.0f, 5.0f));
}

TEST(WeightStringifyTest, AbslStringifyAndWeightToStr) {
  // Test finite values with absl::StrCat and WeightToStr.
  EXPECT_EQ(absl::StrCat(TropicalWeight(1.5f)), "1.5");
  EXPECT_EQ(absl::StrCat(TropicalWeight(0.0f)), "0");
  EXPECT_EQ(absl::StrCat(TropicalWeight(-2.5f)), "-2.5");
  EXPECT_EQ(absl::StrCat(LogWeight(3.14159f)), "3.14159012");
  EXPECT_EQ(absl::StrCat(Log64Weight(2.718281828)), "2.71828183");

  EXPECT_EQ(WeightToStr(TropicalWeight(1.5f)), "1.5");
  EXPECT_EQ(WeightToStr(TropicalWeight(0.0f)), "0");
  EXPECT_EQ(WeightToStr(TropicalWeight(-2.5f)), "-2.5");
  EXPECT_EQ(WeightToStr(LogWeight(3.14159f)), "3.14159012");
  EXPECT_EQ(WeightToStr(Log64Weight(2.718281828)), "2.71828183");

  // Test special infinity and NaN values.
  EXPECT_EQ(absl::StrCat(TropicalWeight(FloatLimits<float>::PosInfinity())),
            "Infinity");
  EXPECT_EQ(absl::StrCat(TropicalWeight(FloatLimits<float>::NegInfinity())),
            "-Infinity");
  EXPECT_EQ(absl::StrCat(TropicalWeight(FloatLimits<float>::NumberBad())),
            "BadNumber");

  EXPECT_EQ(WeightToStr(TropicalWeight(FloatLimits<float>::PosInfinity())),
            "Infinity");
  EXPECT_EQ(WeightToStr(TropicalWeight(FloatLimits<float>::NegInfinity())),
            "-Infinity");
  EXPECT_EQ(WeightToStr(TropicalWeight(FloatLimits<float>::NumberBad())),
            "BadNumber");

  // Verify round-tripping with StrToWeight.
  EXPECT_EQ(StrToWeight<TropicalWeight>(WeightToStr(TropicalWeight(1.5f))),
            TropicalWeight(1.5f));
  EXPECT_EQ(StrToWeight<TropicalWeight>(WeightToStr(TropicalWeight::Zero())),
            TropicalWeight::Zero());
  EXPECT_EQ(StrToWeight<TropicalWeight>(WeightToStr(TropicalWeight::One())),
            TropicalWeight::One());

  const absl::FlagSaver fs;
  absl::SetFlag(&FLAGS_fst_error_fatal, false);
  const TropicalWeight no_w =
      StrToWeight<TropicalWeight>(WeightToStr(TropicalWeight::NoWeight()));
  EXPECT_FALSE(no_w.Member());

  // Test fallback in WeightToStr for non-AbslStringify composite weights.
  StringWeight<int> sw;
  sw.PushBack(10);
  sw.PushBack(20);
  EXPECT_EQ(WeightToStr(sw), "10_20");
}

TEST(LexicographicWeightTest, QuantizeUsesDelta) {
  using Weight = LexicographicWeight<TropicalWeight, TropicalWeight>;
  const Weight w(TropicalWeight(1.23f), TropicalWeight(2.77f));
  const Weight quantized = w.Quantize(0.5f);
  EXPECT_EQ(quantized.Value1(), TropicalWeight(1.0f));
  EXPECT_EQ(quantized.Value2(), TropicalWeight(3.0f));
  EXPECT_EQ(w.Quantize(), Weight(w.Value1().Quantize(), w.Value2().Quantize()));
}

TEST(SignedLogWeightTest, MixedApproxEqual) {
  const LogWeight lw(2.0f);
  const SignedLogWeight slw(lw);
  EXPECT_TRUE(ApproxEqual(lw, slw));
  EXPECT_TRUE(ApproxEqual(slw, lw));
  const LogWeight other(3.0f);
  EXPECT_FALSE(ApproxEqual(other, slw));
  EXPECT_FALSE(ApproxEqual(slw, other));
}

TEST(SignedLogWeightTest, ConvertNegativelySignedZero) {
  const SignedLogWeight negative_zero =
      Minus(SignedLogWeight::Zero(), SignedLogWeight::Zero());
  ASSERT_FALSE(negative_zero.IsPositive());
  ASSERT_EQ(negative_zero, SignedLogWeight::Zero());
  EXPECT_EQ((WeightConvert<SignedLogWeight, LogWeight>()(negative_zero)),
            LogWeight::Zero());
  EXPECT_EQ((WeightConvert<SignedLogWeight, TropicalWeight>()(negative_zero)),
            TropicalWeight::Zero());
}

TEST(RealWeightTest, AdderPropagatesNonMembersThroughInfinity) {
  TestRealAdderInfinity<RealWeight>();
  TestRealAdderInfinity<Real64Weight>();
}

TEST(FloatWeightTest, NaturalLessSpecializations) {
  NaturalLess<TropicalWeight> trop_less;
  NaturalLess<MinMaxWeight> mm_less;

  // Regular ordered values.
  EXPECT_TRUE(trop_less(TropicalWeight(1.0f), TropicalWeight(2.0f)));
  EXPECT_FALSE(trop_less(TropicalWeight(2.0f), TropicalWeight(1.0f)));
  EXPECT_FALSE(trop_less(TropicalWeight(1.0f), TropicalWeight(1.0f)));

  EXPECT_TRUE(mm_less(MinMaxWeight(1.0f), MinMaxWeight(2.0f)));
  EXPECT_FALSE(mm_less(MinMaxWeight(2.0f), MinMaxWeight(1.0f)));
  EXPECT_FALSE(mm_less(MinMaxWeight(1.0f), MinMaxWeight(1.0f)));

  // Zero and One.
  // For TropicalWeight: One() is 0, Zero() is +inf.
  EXPECT_TRUE(trop_less(TropicalWeight::One(), TropicalWeight::Zero()));
  EXPECT_FALSE(trop_less(TropicalWeight::Zero(), TropicalWeight::One()));

  // For MinMaxWeight: One() is -inf, Zero() is +inf.
  EXPECT_TRUE(mm_less(MinMaxWeight::One(), MinMaxWeight::Zero()));
  EXPECT_FALSE(mm_less(MinMaxWeight::Zero(), MinMaxWeight::One()));
  EXPECT_TRUE(mm_less(MinMaxWeight::One(), MinMaxWeight(0.0f)));
  EXPECT_TRUE(mm_less(MinMaxWeight(0.0f), MinMaxWeight::Zero()));

  // Negative infinity.
  // In TropicalWeight, -inf is not a member (!Member()), so trop_less returns
  // false.
  const TropicalWeight trop_neg_inf(FloatLimits<float>::NegInfinity());
  EXPECT_FALSE(trop_less(trop_neg_inf, TropicalWeight(0.0f)));
  EXPECT_FALSE(trop_less(TropicalWeight(0.0f), trop_neg_inf));
  EXPECT_FALSE(trop_less(trop_neg_inf, trop_neg_inf));

  // In MinMaxWeight, -inf is a valid member (One()), so -inf < 0 is true.
  const MinMaxWeight mm_neg_inf(FloatLimits<float>::NegInfinity());
  EXPECT_TRUE(mm_less(mm_neg_inf, MinMaxWeight(0.0f)));
  EXPECT_FALSE(mm_less(MinMaxWeight(0.0f), mm_neg_inf));

  // NaNs (NoWeight).
  EXPECT_FALSE(trop_less(TropicalWeight::NoWeight(), TropicalWeight(1.0f)));
  EXPECT_FALSE(trop_less(TropicalWeight(1.0f), TropicalWeight::NoWeight()));
  EXPECT_FALSE(
      trop_less(TropicalWeight::NoWeight(), TropicalWeight::NoWeight()));

  EXPECT_FALSE(mm_less(MinMaxWeight::NoWeight(), MinMaxWeight(1.0f)));
  EXPECT_FALSE(mm_less(MinMaxWeight(1.0f), MinMaxWeight::NoWeight()));
  EXPECT_FALSE(mm_less(MinMaxWeight::NoWeight(), MinMaxWeight::NoWeight()));

  // Verify exact equivalence with generic: w1 != w2 && Plus(w1, w2) == w1.
  auto GenericLess = [](const auto& w1, const auto& w2) {
    return w1 != w2 && Plus(w1, w2) == w1;
  };
  const std::vector<float> values = {FloatLimits<float>::NegInfinity(),
                                     -10.0f,
                                     -0.5f,
                                     0.0f,
                                     0.5f,
                                     10.0f,
                                     FloatLimits<float>::PosInfinity(),
                                     FloatLimits<float>::NumberBad()};
  for (const float v1 : values) {
    for (const float v2 : values) {
      const TropicalWeight tw1(v1);
      const TropicalWeight tw2(v2);
      EXPECT_EQ(trop_less(tw1, tw2), GenericLess(tw1, tw2))
          << "Mismatch for TropicalWeight(" << v1 << ", " << v2 << ")";

      const MinMaxWeight mw1(v1);
      const MinMaxWeight mw2(v2);
      EXPECT_EQ(mm_less(mw1, mw2), GenericLess(mw1, mw2))
          << "Mismatch for MinMaxWeight(" << v1 << ", " << v2 << ")";
    }
  }
}

TEST(StringWeightTest, ZeroLabelIsIdentity) {
  using LeftWeight = StringWeight<int, STRING_LEFT>;
  using RightWeight = StringWeight<int, STRING_RIGHT>;

  // Pushing 0 (epsilon) onto an empty weight yields One().
  EXPECT_EQ(LeftWeight(0), LeftWeight::One());
  LeftWeight empty_w;
  empty_w.PushFront(0);
  EXPECT_EQ(empty_w, LeftWeight::One());
  EXPECT_EQ(empty_w.Size(), 0);
  empty_w.PushBack(0);
  EXPECT_EQ(empty_w, LeftWeight::One());
  EXPECT_EQ(empty_w.Size(), 0);

  // Pushing 0 (epsilon) onto a non-empty weight is a no-op and does not
  // corrupt internal state.
  LeftWeight w(1);
  w.PushBack(0);
  EXPECT_EQ(w, LeftWeight(1));
  EXPECT_EQ(w.Size(), 1);
  EXPECT_EQ(WeightToStr(w), "1");
  EXPECT_EQ(w.Reverse().Reverse(), w);

  w.PushFront(0);
  EXPECT_EQ(w, LeftWeight(1));
  EXPECT_EQ(w.Size(), 1);
  EXPECT_EQ(WeightToStr(w), "1");
  EXPECT_EQ(w.Reverse().Reverse(), w);

  w.PushBack(2);
  EXPECT_EQ(w.Size(), 2);
  EXPECT_EQ(WeightToStr(w), "1_2");
  EXPECT_EQ(w.Reverse().Reverse(), w);

  // Range construction and stream parsing with 0s skip epsilon labels.
  const std::vector<int> labels = {0, 1, 0, 2, 0};
  const LeftWeight from_range(labels.begin(), labels.end());
  EXPECT_EQ(from_range, w);
  EXPECT_EQ(from_range.Reverse().Reverse(), from_range);

  LeftWeight parsed;
  {
    SpanInStream is("1_0");
    is >> parsed;
    EXPECT_FALSE(is.fail());
  }
  EXPECT_EQ(parsed, LeftWeight(1));
  EXPECT_EQ(parsed.Reverse().Reverse(), parsed);

  // Right string semiring operations (which use ReverseIterator and PushFront)
  // preserve invariants when 0 is pushed.
  RightWeight rw(1);
  rw.PushBack(0);
  rw.PushFront(0);
  rw.PushBack(2);
  EXPECT_EQ(rw.Size(), 2);
  EXPECT_EQ(Plus(rw, RightWeight(2)), RightWeight(2));
  EXPECT_EQ(Divide(rw, RightWeight(2), DIVIDE_RIGHT), RightWeight(1));
}

TEST(StringWeightTest, ReverseIteratorReset) {
  using Weight = StringWeight<int>;

  // Reset() on an empty StringWeight (One()) must keep Done() true.
  const Weight empty = Weight::One();
  Weight::ReverseIterator empty_iter(empty);
  EXPECT_TRUE(empty_iter.Done());
  empty_iter.Reset();
  EXPECT_TRUE(empty_iter.Done());

  // Reset() on a non-empty StringWeight restarts backward traversal.
  const std::vector<int> labels = {10, 20, 30};
  const Weight w(labels.begin(), labels.end());
  Weight::ReverseIterator iter(w);
  std::vector<int> pass1;
  for (; !iter.Done(); iter.Next()) {
    pass1.push_back(iter.Value());
  }
  EXPECT_THAT(pass1, ::testing::ElementsAre(30, 20, 10));
  EXPECT_TRUE(iter.Done());

  iter.Reset();
  EXPECT_FALSE(iter.Done());
  std::vector<int> pass2;
  for (; !iter.Done(); iter.Next()) {
    pass2.push_back(iter.Value());
  }
  EXPECT_THAT(pass2, ::testing::ElementsAre(30, 20, 10));
}

TEST(UnionWeightTest, NonMemberConstructionAndOperations) {
  using RestrictGallic = GallicWeight<int, TropicalWeight, GALLIC_RESTRICT>;
  using GenGallic = GallicWeight<int, TropicalWeight, GALLIC>;
  using StringW = StringWeight<int, GallicStringType(GALLIC_RESTRICT)>;

  const GenGallic valid(StringW(1), TropicalWeight(2.0f));
  ASSERT_TRUE(valid.Member());

  // 1. Constructing a UnionWeight / GallicWeight from a non-member element
  // (NoWeight or -inf) must produce a non-member weight distinct from Zero().
  const RestrictGallic non_member_elem(
      StringW(1), TropicalWeight(FloatLimits<float>::NegInfinity()));
  ASSERT_FALSE(non_member_elem.Member());

  const GenGallic from_no_weight(RestrictGallic::NoWeight());
  const GenGallic from_neg_inf(
      StringW(1), TropicalWeight(FloatLimits<float>::NegInfinity()));
  GenGallic from_push_back;
  from_push_back.PushBack(non_member_elem, true);

  // 2. Dividing by a singleton {W::Zero()} pushes a non-member element onto an
  // initially empty UnionWeight quotient.
  const GenGallic singleton_zero(StringW::One(), TropicalWeight::Zero());
  ASSERT_TRUE(singleton_zero.Member());
  ASSERT_NE(singleton_zero, GenGallic::Zero());
  const GenGallic div_by_singleton_zero =
      Divide(GenGallic::One(), singleton_zero, DIVIDE_LEFT);

  for (const GenGallic& bad :
       {from_no_weight, from_neg_inf, from_push_back, div_by_singleton_zero}) {
    EXPECT_FALSE(bad.Member());
    EXPECT_NE(bad, GenGallic::Zero());
    EXPECT_EQ(WeightToStr(bad), "BadSet");
    EXPECT_FALSE(Plus(bad, valid).Member());
    EXPECT_FALSE(Plus(valid, bad).Member());
    EXPECT_FALSE(Times(bad, valid).Member());
    EXPECT_FALSE(Times(valid, bad).Member());
    EXPECT_FALSE(Divide(bad, valid, DIVIDE_LEFT).Member());
    EXPECT_FALSE(Divide(valid, bad, DIVIDE_LEFT).Member());
    EXPECT_FALSE(bad.Quantize().Member());
    EXPECT_FALSE(bad.Reverse().Member());

    std::stringstream strm;
    bad.Write(strm);
    GenGallic round_trip = valid;
    round_trip.Read(strm);
    EXPECT_FALSE(round_trip.Member());
  }
}

TEST(WeightConvertTest, UnspecializedPrimaryTemplateIsDeleted) {
  struct UnspecializedWeight {};
  static_assert(
      !std::is_invocable_v<const WeightConvert<UnspecializedWeight, LogWeight>&,
                           const UnspecializedWeight&>);
  static_assert(
      !std::is_invocable_v<const WeightConvert<TropicalWeight, MinMaxWeight>&,
                           const TropicalWeight&>);
  static_assert(
      std::is_invocable_v<const WeightConvert<TropicalWeight, LogWeight>&,
                          const TropicalWeight&>);
  static_assert(std::is_invocable_v<
                const WeightConvert<UnspecializedWeight, UnspecializedWeight>&,
                const UnspecializedWeight&>);
}

TEST(WeightGenerateTest, UnspecializedPrimaryTemplateIsDeleted) {
  struct UnspecializedWeight {};
  static_assert(
      !std::is_default_constructible_v<WeightGenerate<UnspecializedWeight>>);
  static_assert(!std::is_invocable_v<WeightGenerate<UnspecializedWeight>>);
  static_assert(
      std::is_invocable_v<WeightGenerate<TropicalWeight>, absl::BitGenRef>);
}

}  // namespace
}  // namespace fst

int main(int argc, char** argv) {
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
