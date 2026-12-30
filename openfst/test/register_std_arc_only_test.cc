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
// Tests FST type registrations under default and register_std_arc_only builds.

#include <memory>
#include <sstream>
#include <vector>

#include "gtest/gtest.h"
#include "absl/strings/string_view.h"
#include "openfst/lib/arc.h"
#include "openfst/lib/float-weight.h"
#include "openfst/lib/fst.h"
#include "openfst/lib/register.h"
#include "openfst/lib/shortest-distance.h"
#include "openfst/lib/vector-fst.h"

namespace fst {
namespace {

constexpr absl::string_view kCoreAndExtensionTypes[] = {
    "vector",
    "const",
    "edit",
    "compact_string",
    "compact_weighted_string",
    "compact_acceptor",
    "compact_unweighted",
    "compact_unweighted_acceptor",
    "arc_lookahead",
    "ilabel_lookahead",
    "olabel_lookahead",
    "phi",
    "input_phi",
    "output_phi",
    "rho",
    "input_rho",
    "output_rho",
    "sigma",
    "input_sigma",
    "output_sigma",
};

constexpr absl::string_view kNGramType = "ngram";

TEST(RegisterStdArcOnlyTest, StdArcTypesAlwaysRegistered) {
  auto* std_reg = FstRegister<StdArc>::GetRegister();
  for (absl::string_view type : kCoreAndExtensionTypes) {
    EXPECT_NE(std_reg->GetReader(type), nullptr) << "StdArc reader: " << type;
    EXPECT_NE(std_reg->GetConverter(type), nullptr)
        << "StdArc converter: " << type;
  }
  EXPECT_NE(std_reg->GetReader(kNGramType), nullptr);
  EXPECT_NE(std_reg->GetConverter(kNGramType), nullptr);
}

TEST(RegisterStdArcOnlyTest, LogAndLog64RegistrationMatchesFlag) {
  auto* log_reg = FstRegister<LogArc>::GetRegister();
  auto* log64_reg = FstRegister<Log64Arc>::GetRegister();

#ifdef OPENFST_EXPECT_STD_ARC_ONLY
  for (absl::string_view type : kCoreAndExtensionTypes) {
    EXPECT_EQ(log_reg->GetReader(type), nullptr) << "LogArc reader: " << type;
    EXPECT_EQ(log_reg->GetConverter(type), nullptr)
        << "LogArc converter: " << type;
    EXPECT_EQ(log64_reg->GetReader(type), nullptr)
        << "Log64Arc reader: " << type;
    EXPECT_EQ(log64_reg->GetConverter(type), nullptr)
        << "Log64Arc converter: " << type;
  }
  EXPECT_EQ(log_reg->GetReader(kNGramType), nullptr);
  EXPECT_EQ(log_reg->GetConverter(kNGramType), nullptr);
#else
  for (absl::string_view type : kCoreAndExtensionTypes) {
    EXPECT_NE(log_reg->GetReader(type), nullptr) << "LogArc reader: " << type;
    EXPECT_NE(log_reg->GetConverter(type), nullptr)
        << "LogArc converter: " << type;
    EXPECT_NE(log64_reg->GetReader(type), nullptr)
        << "Log64Arc reader: " << type;
    EXPECT_NE(log64_reg->GetConverter(type), nullptr)
        << "Log64Arc converter: " << type;
  }
  EXPECT_NE(log_reg->GetReader(kNGramType), nullptr);
  EXPECT_NE(log_reg->GetConverter(kNGramType), nullptr);
#endif
}

TEST(RegisterStdArcOnlyTest, StdArcGenericReadRoundTrip) {
  StdVectorFst original;
  const StdArc::StateId s0 = original.AddState();
  const StdArc::StateId s1 = original.AddState();
  original.SetStart(s0);
  original.SetFinal(s1, StdArc::Weight::One());
  original.AddArc(s0, StdArc(1, 2, StdArc::Weight(0.5f), s1));

  std::stringstream ss;
  ASSERT_TRUE(original.Write(ss, FstWriteOptions()));
  std::unique_ptr<Fst<StdArc>> read_fst(
      Fst<StdArc>::Read(ss, FstReadOptions()));
  ASSERT_NE(read_fst, nullptr);
  EXPECT_EQ(read_fst->Start(), s0);
}

TEST(RegisterStdArcOnlyTest, LogAndLog64ArcGenericReadMatchFlag) {
  VectorFst<LogArc> original_log;
  const LogArc::StateId s0 = original_log.AddState();
  original_log.SetStart(s0);
  original_log.SetFinal(s0, LogWeight::One());

  std::stringstream ss_log;
  ASSERT_TRUE(original_log.Write(ss_log, FstWriteOptions()));
  std::unique_ptr<Fst<LogArc>> read_log(
      Fst<LogArc>::Read(ss_log, FstReadOptions()));

  VectorFst<Log64Arc> original_log64;
  const Log64Arc::StateId s64 = original_log64.AddState();
  original_log64.SetStart(s64);
  original_log64.SetFinal(s64, Log64Weight::One());

  std::stringstream ss_log64;
  ASSERT_TRUE(original_log64.Write(ss_log64, FstWriteOptions()));
  std::unique_ptr<Fst<Log64Arc>> read_log64(
      Fst<Log64Arc>::Read(ss_log64, FstReadOptions()));

#ifdef OPENFST_EXPECT_STD_ARC_ONLY
  EXPECT_EQ(read_log, nullptr);
  EXPECT_EQ(read_log64, nullptr);
#else
  EXPECT_NE(read_log, nullptr);
  EXPECT_NE(read_log64, nullptr);
#endif
}

TEST(RegisterStdArcOnlyTest, InMemoryLogArcOperationsWorkWithoutRegistration) {
  StdVectorFst std_fst;
  const StdArc::StateId s0 = std_fst.AddState();
  const StdArc::StateId s1 = std_fst.AddState();
  std_fst.SetStart(s0);
  std_fst.SetFinal(s1, StdArc::Weight::One());
  std_fst.AddArc(s0, StdArc(1, 1, StdArc::Weight(1.0f), s1));
  std_fst.AddArc(s0, StdArc(2, 2, StdArc::Weight(1.0f), s1));

  VectorFst<LogArc> log_fst;
  Cast(std_fst, &log_fst);
  std::vector<LogWeight> distance;
  ShortestDistance(log_fst, &distance, /*reverse=*/true);
  ASSERT_EQ(distance.size(), 2u);
  EXPECT_NEAR(distance[s0].Value(), 0.3068528f, 1e-4f);
}

}  // namespace
}  // namespace fst
