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
// Unit test for Encode.

#include "openfst/lib/encode.h"

#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <sstream>
#include <string>

#include "openfst/compat/file_path.h"
#include "gtest/gtest.h"
#include "openfst/lib/arc.h"
#include "openfst/lib/equal.h"
#include "openfst/lib/properties.h"
#include "openfst/lib/symbol-table.h"
#include "openfst/lib/topsort.h"
#include "openfst/lib/util.h"
#include "openfst/lib/vector-fst.h"
#include "openfst/lib/verify.h"

namespace fst {
namespace {

using Arc = StdArc;
using StateId = Arc::StateId;
using Weight = Arc::Weight;
using Label = Arc::Label;

class EncodeTest : public testing::Test {
 protected:
  void SetUp() override {
    const std::string path =
        JoinPath(std::string("."),
                       "openfst/test/testdata/encode");
    const std::string encode1_name = JoinPath(path, "e1.fst");
    const std::string e_cd_name = JoinPath(path, "e1_cd.fst");
    const std::string d_cd_name = JoinPath(path, "delayed_e_cd.fst");

    pfst_.reset(VectorFst<Arc>::Read(encode1_name));
    pfst_cd_.reset(VectorFst<Arc>::Read(e_cd_name));
    dfst_cd_.reset(VectorFst<Arc>::Read(d_cd_name));
  }

  std::unique_ptr<const VectorFst<Arc>> pfst_;
  std::unique_ptr<const VectorFst<Arc>> pfst_cd_;
  std::unique_ptr<const VectorFst<Arc>> dfst_cd_;
};

TEST_F(EncodeTest, EncodeLabels) {
  VectorFst<Arc> nfst;

  VectorFst<Arc> vfst(*pfst_);

  EncodeMapper<Arc> encoder(kEncodeLabels);
  EXPECT_EQ(encoder.Type(), ENCODE);
  Encode(&vfst, &encoder);
  ASSERT_TRUE(Verify(vfst));
  ASSERT_TRUE(vfst.Properties(kAcceptor, false));

  Decode(&vfst, encoder);

  ASSERT_TRUE(Verify(vfst));
  ASSERT_FALSE(vfst.Properties(kAcceptor, false));
  ASSERT_TRUE(Equal(*pfst_, vfst));

  Encode(&nfst, &encoder);
  ASSERT_TRUE(Verify(nfst));
  ASSERT_TRUE(nfst.Properties(kAcceptor, false));
}

TEST_F(EncodeTest, EncodeWeights) {
  VectorFst<Arc> vfst(*pfst_);

  EncodeMapper<Arc> encoder(kEncodeWeights);
  Encode(&vfst, &encoder);
  ASSERT_FALSE(vfst.Properties(kAcceptor | kWeighted, false));
  ASSERT_EQ(kUnweighted | kUnweightedCycles,
            vfst.Properties(kUnweighted | kUnweightedCycles, false));
  ASSERT_EQ(kNotAcceptor, vfst.Properties(kNotAcceptor, true));
  ASSERT_TRUE(Verify(vfst));

  Decode(&vfst, encoder);
  ASSERT_TRUE(Verify(vfst));
  constexpr auto dprops = kNotAcceptor | kWeighted;
  ASSERT_EQ(dprops, vfst.Properties(dprops, true));
  ASSERT_TRUE(Equal(*pfst_cd_, vfst));
}

TEST_F(EncodeTest, EncodeLabelWeights) {
  VectorFst<Arc> vfst(*pfst_);

  EncodeMapper<Arc> encoder(kEncodeWeights | kEncodeLabels);
  Encode(&vfst, &encoder);
  ASSERT_TRUE(Verify(vfst));
  constexpr auto eprops = kAcceptor | kUnweighted | kUnweightedCycles;
  ASSERT_EQ(eprops, vfst.Properties(eprops, false));

  Decode(&vfst, encoder);
  ASSERT_TRUE(Verify(vfst));
  constexpr auto dprops = kNotAcceptor | kWeighted;
  ASSERT_EQ(dprops, vfst.Properties(dprops, true));
  ASSERT_TRUE(Equal(*pfst_cd_, vfst));
}

TEST_F(EncodeTest, EncodeLabelsFst) {
  VectorFst<Arc> nfst;

  EncodeMapper<Arc> encoder(kEncodeLabels);
  EncodeFst<Arc> dfst1(*pfst_, &encoder);
  ASSERT_TRUE(Verify(dfst1));
  ASSERT_TRUE(dfst1.Properties(kAcceptor, false));

  DecodeFst<Arc> dfst2(dfst1, encoder);
  ASSERT_FALSE(dfst2.Properties(kAcceptor, false));
  ASSERT_TRUE(Verify(dfst2));
  ASSERT_TRUE(Equal(*pfst_, dfst2));

  DecodeFst<Arc> ndfst(nfst, encoder);
  ASSERT_TRUE(Verify(ndfst));
  ASSERT_TRUE(ndfst.Properties(kAcceptor, false));
  ASSERT_TRUE(Equal(nfst, ndfst));
}

TEST_F(EncodeTest, EncodeWeightsFst) {
  EncodeMapper<Arc> encoder(kEncodeWeights);
  EncodeFst<Arc> dfst1(*pfst_, &encoder);
  VectorFst<Arc> vfst1(dfst1);
  TopSort(&vfst1);
  ASSERT_TRUE(Verify(dfst1));
  ASSERT_EQ(kUnweighted | kUnweightedCycles,
            vfst1.Properties(kUnweighted | kUnweightedCycles, false));
  ASSERT_EQ(kNotAcceptor, vfst1.Properties(kNotAcceptor, true));

  DecodeFst<Arc> dfst2(dfst1, encoder);
  VectorFst<Arc> vfst2(dfst2);
  TopSort(&vfst2);
  ASSERT_TRUE(Verify(dfst2));
  ASSERT_TRUE(Equal(*dfst_cd_, vfst2));
}

TEST_F(EncodeTest, EncodeLabelWeightsFst) {
  EncodeMapper<Arc> encoder(kEncodeLabels | kEncodeWeights);
  EncodeFst<Arc> dfst1(*pfst_, &encoder);
  VectorFst<Arc> vfst1(dfst1);
  TopSort(&vfst1);
  ASSERT_TRUE(Verify(dfst1));
  constexpr auto props = kAcceptor | kUnweighted | kUnweightedCycles;
  ASSERT_EQ(props, dfst1.Properties(props, false));

  DecodeFst<Arc> dfst2(vfst1, encoder);
  VectorFst<Arc> vfst2(dfst2);
  TopSort(&vfst2);
  ASSERT_TRUE(Verify(dfst2));
  ASSERT_TRUE(Equal(*dfst_cd_, vfst2));

  for (const bool safe : {false, true}) {
    DecodeFst<Arc> cfst(dfst2, safe);
    VectorFst<Arc> vfst3(cfst);
    TopSort(&vfst3);
    ASSERT_TRUE(Verify(dfst2));
    ASSERT_TRUE(Equal(*dfst_cd_, vfst3));
  }
}

TEST_F(EncodeTest, EncodeDeterminismTest) {
  VectorFst<Arc> fst;
  const auto s = fst.AddState();
  fst.SetStart(s);
  fst.EmplaceArc(s, 0, 0, Weight(1.0f), s);
  fst.SetFinal(s, Weight(1.0f));

  EXPECT_EQ(kIDeterministic, fst.Properties(kIDeterministic, true));
  EXPECT_EQ(1, fst.NumStates());

  EncodeMapper<Arc> encoder(kEncodeLabels | kEncodeWeights);
  Encode(&fst, &encoder);
  constexpr auto eprops =
      kIDeterministic | kUnweighted | kUnweightedCycles | kAcceptor;
  EXPECT_EQ(eprops, fst.Properties(eprops, false));
  EXPECT_EQ(2, fst.NumStates());

  Decode(&fst, encoder);
  constexpr auto dprops = kIDeterministic | kWeighted;
  EXPECT_EQ(dprops, fst.Properties(dprops, true));
  EXPECT_EQ(1, fst.NumStates());
}

TEST_F(EncodeTest, EncodeIOTest) {
  EncodeMapper<Arc> encoder1(kEncodeLabels | kEncodeWeights);
  EncodeFst<Arc> dfst1(*pfst_, &encoder1);
  VectorFst<Arc> vfst1(dfst1);
  TopSort(&vfst1);
  ASSERT_TRUE(Verify(dfst1));
  constexpr auto eprops = kAcceptor | kUnweighted | kUnweightedCycles;
  ASSERT_EQ(eprops, dfst1.Properties(eprops, false));

  const std::string filename =
      JoinPath(::testing::TempDir(), "test.codex");
  encoder1.Write(filename);

  std::unique_ptr<EncodeMapper<Arc>> encoder2(
      EncodeMapper<Arc>::Read(filename));
  DecodeFst<Arc> dfst2(dfst1, *encoder2);
  VectorFst<Arc> vfst2(dfst2);
  TopSort(&vfst2);
  ASSERT_TRUE(Verify(dfst2));
  ASSERT_TRUE(Equal(*dfst_cd_, vfst2));
}

// Verifies that EncodeMapper Write/Read round-trips attached symbol tables.
TEST_F(EncodeTest, EncodeIOSymbolsTest) {
  SymbolTable isyms("in");
  isyms.AddSymbol("eps", 0);
  isyms.AddSymbol("a", 1);
  SymbolTable osyms("out");
  osyms.AddSymbol("eps", 0);
  osyms.AddSymbol("x", 1);

  VectorFst<Arc> vfst(*pfst_);
  vfst.SetInputSymbols(&isyms);
  vfst.SetOutputSymbols(&osyms);

  EncodeMapper<Arc> encoder1(kEncodeLabels | kEncodeWeights);
  Encode(&vfst, &encoder1);

  std::ostringstream oss;
  ASSERT_TRUE(encoder1.Write(oss, "mem"));

  std::istringstream iss(oss.str());
  std::unique_ptr<EncodeMapper<Arc>> encoder2(
      EncodeMapper<Arc>::Read(iss, "mem"));
  ASSERT_NE(encoder2, nullptr);
  ASSERT_NE(encoder2->InputSymbols(), nullptr);
  ASSERT_NE(encoder2->OutputSymbols(), nullptr);
  EXPECT_TRUE(CompatSymbols(&isyms, encoder2->InputSymbols()));
  EXPECT_TRUE(CompatSymbols(&osyms, encoder2->OutputSymbols()));

  // Re-writing the read mapper must also succeed.
  std::ostringstream oss2;
  EXPECT_TRUE(encoder2->Write(oss2, "mem2"));

  Decode(&vfst, *encoder2);
  EXPECT_TRUE(CompatSymbols(&isyms, vfst.InputSymbols()));
  EXPECT_TRUE(CompatSymbols(&osyms, vfst.OutputSymbols()));
  EXPECT_TRUE(Equal(*pfst_cd_, vfst));
}

// Rejects header sizes exceeding kMaxSize and large sizes on truncated streams.
TEST(EncodeReadTest, OversizedOrTruncatedTableFails) {
  using Table = internal::EncodeTable<StdArc>;

  // Sizes exceeding kMaxSize must be rejected before reading any triples.
  for (const size_t bad_size : {static_cast<size_t>(Table::kMaxSize + 1),
                                std::numeric_limits<size_t>::max()}) {
    EncodeTableHeader hdr;
    hdr.SetArcType(StdArc::Type());
    hdr.SetFlags(kEncodeLabels | kEncodeWeights);
    hdr.SetSize(bad_size);

    // Via stream header read: header succeeds, body is never touched.
    std::ostringstream oss;
    ASSERT_TRUE(hdr.Write(oss, "mem"));
    std::istringstream iss(oss.str());
    EXPECT_EQ(std::unique_ptr<EncodeMapper<StdArc>>(
                  EncodeMapper<StdArc>::Read(iss, "mem")),
              nullptr);
    EXPECT_FALSE(iss.fail());
    EXPECT_FALSE(iss.eof());

    // Via pre-read header passed directly.
    std::istringstream empty_body;
    EXPECT_EQ(std::unique_ptr<Table>(Table::Read(empty_body, "mem", &hdr)),
              nullptr);
    EXPECT_FALSE(empty_body.fail());
    EXPECT_FALSE(empty_body.eof());
  }

  // Large sizes within [kMaxReserveSize + 1, kMaxSize] on an empty body must
  // cap upfront reservation and fail cleanly on EOF rather than OOMing.
  for (const size_t large_size :
       {Table::kMaxReserveSize + 1, static_cast<size_t>(Table::kMaxSize)}) {
    EncodeTableHeader hdr;
    hdr.SetArcType(StdArc::Type());
    hdr.SetFlags(kEncodeLabels | kEncodeWeights);
    hdr.SetSize(large_size);

    std::istringstream empty_body;
    EXPECT_EQ(std::unique_ptr<Table>(Table::Read(empty_body, "mem", &hdr)),
              nullptr);
    EXPECT_TRUE(empty_body.eof());
  }
}

// Rejects streams truncated at any byte boundary before the complete payload.
TEST(EncodeReadTest, TruncatedMidPayloadFails) {
  SymbolTable isyms("in");
  isyms.AddSymbol("a", 1);
  SymbolTable osyms("out");
  osyms.AddSymbol("b", 1);

  VectorFst<StdArc> fst;
  const auto s0 = fst.AddState();
  const auto s1 = fst.AddState();
  fst.SetStart(s0);
  fst.SetFinal(s1, StdArc::Weight(0.25f));
  fst.EmplaceArc(s0, 1, 2, StdArc::Weight(0.5f), s1);
  fst.EmplaceArc(s0, 3, 4, StdArc::Weight(1.5f), s1);
  fst.SetInputSymbols(&isyms);
  fst.SetOutputSymbols(&osyms);

  EncodeMapper<StdArc> encoder(kEncodeLabels | kEncodeWeights);
  Encode(&fst, &encoder);
  std::ostringstream oss;
  ASSERT_TRUE(encoder.Write(oss, "mem"));
  const std::string bytes = oss.str();
  ASSERT_GT(bytes.size(), 0);

  for (size_t len = 0; len < bytes.size(); ++len) {
    std::istringstream iss(bytes.substr(0, len));
    EXPECT_EQ(std::unique_ptr<EncodeMapper<StdArc>>(
                  EncodeMapper<StdArc>::Read(iss, "truncated")),
              nullptr)
        << "Expected failure at truncated length " << len << " of "
        << bytes.size();
  }
}

// Rejects encode tables whose embedded symbol tables fail to read (e.g. bad
// magic number or negative size), rather than returning a table with null
// symbol pointers.
TEST(EncodeReadTest, CorruptSymbolTableFails) {
  // Starts with a bad magic number (rejected immediately when magic validation
  // is enabled) followed by a valid name/available_key and a negative symbol
  // count (rejected even when magic validation is disabled), with trailing
  // padding so the stream never hits EOF.
  const std::string bad_symtab = []() {
    std::ostringstream oss;
    const int32_t bad_magic = 0x12345678;
    const std::string name = "x";
    const int64_t available_key = 0;
    const int64_t bad_size = -5;
    WriteType(oss, bad_magic);
    WriteType(oss, name);
    WriteType(oss, available_key);
    WriteType(oss, bad_size);
    oss << std::string(64, '\0');
    return oss.str();
  }();

  // Corrupt input or output symbol table alone.
  for (const uint8_t sym_flag :
       {internal::kEncodeHasISymbols, internal::kEncodeHasOSymbols}) {
    EncodeTableHeader hdr;
    hdr.SetArcType(StdArc::Type());
    hdr.SetFlags(kEncodeLabels | sym_flag);
    hdr.SetSize(0);
    std::ostringstream oss;
    ASSERT_TRUE(hdr.Write(oss, "mem"));
    oss << bad_symtab;

    std::istringstream iss(oss.str());
    EXPECT_EQ(std::unique_ptr<EncodeMapper<StdArc>>(
                  EncodeMapper<StdArc>::Read(iss, "bad_syms")),
              nullptr)
        << "sym_flag=" << static_cast<int>(sym_flag);
  }

  // Valid input symbol table followed by corrupt output symbol table.
  {
    SymbolTable isyms("in");
    isyms.AddSymbol("a", 1);
    EncodeTableHeader hdr;
    hdr.SetArcType(StdArc::Type());
    hdr.SetFlags(kEncodeLabels | internal::kEncodeHasISymbols |
                 internal::kEncodeHasOSymbols);
    hdr.SetSize(0);
    std::ostringstream oss;
    ASSERT_TRUE(hdr.Write(oss, "mem"));
    ASSERT_TRUE(isyms.Write(oss));
    oss << bad_symtab;

    std::istringstream iss(oss.str());
    EXPECT_EQ(std::unique_ptr<EncodeMapper<StdArc>>(
                  EncodeMapper<StdArc>::Read(iss, "valid_isyms_bad_osyms")),
              nullptr);
  }
}

// Rejects encode tables with a mismatched or empty current-format arc type.
TEST(EncodeReadTest, ArcTypeMismatchFails) {
  VectorFst<StdArc> fst;
  const auto s = fst.AddState();
  fst.SetStart(s);
  fst.SetFinal(s, StdArc::Weight::One());
  fst.EmplaceArc(s, 1, 2, StdArc::Weight(0.5f), s);

  EncodeMapper<StdArc> std_encoder(kEncodeLabels | kEncodeWeights);
  Encode(&fst, &std_encoder);
  std::ostringstream oss;
  ASSERT_TRUE(std_encoder.Write(oss, "mem"));

  // Reading a StdArc encode table as LogArc must fail.
  {
    std::istringstream iss(oss.str());
    EXPECT_EQ(std::unique_ptr<EncodeMapper<LogArc>>(
                  EncodeMapper<LogArc>::Read(iss, "mismatch")),
              nullptr);
  }

  // Pre-read header with mismatched arc type must also fail.
  {
    EncodeTableHeader hdr;
    hdr.SetArcType(LogArc::Type());
    hdr.SetFlags(kEncodeLabels);
    hdr.SetSize(0);
    std::istringstream empty_body;
    EXPECT_EQ(std::unique_ptr<EncodeMapper<StdArc>>(EncodeMapper<StdArc>::Read(
                  empty_body, "mismatch_hdr", ENCODE, &hdr)),
              nullptr);
  }

  // Current-format header with empty arc type must fail.
  {
    EncodeTableHeader hdr;
    hdr.SetArcType("");
    hdr.SetFlags(kEncodeLabels);
    hdr.SetSize(0);
    std::ostringstream bad_oss;
    ASSERT_TRUE(hdr.Write(bad_oss, "empty_arctype"));

    std::istringstream iss(bad_oss.str());
    EXPECT_EQ(std::unique_ptr<EncodeMapper<StdArc>>(
                  EncodeMapper<StdArc>::Read(iss, "empty_arctype")),
              nullptr);
    EXPECT_TRUE(iss.fail());
    EXPECT_FALSE(iss.eof());
  }
}

// Reads deprecated headers (clearing any prior arc type on header reuse) and
// rejects negative deprecated sizes.
TEST(EncodeReadTest, DeprecatedHeaderFormat) {
  // Valid deprecated header with one triple.
  {
    std::ostringstream oss;
    WriteType(oss, internal::kEncodeDeprecatedMagicNumber);
    const uint32_t flags = kEncodeLabels | kEncodeWeights;
    WriteType(oss, flags);
    const int64_t size = 1;
    WriteType(oss, size);
    const StdArc::Label ilabel = 1;
    const StdArc::Label olabel = 2;
    const StdArc::Weight weight(0.5f);
    WriteType(oss, ilabel);
    WriteType(oss, olabel);
    WriteType(oss, weight);

    std::istringstream iss(oss.str());
    std::unique_ptr<EncodeMapper<StdArc>> decoder(
        EncodeMapper<StdArc>::Read(iss, "deprecated", DECODE));
    ASSERT_NE(decoder, nullptr);
    const StdArc decoded = (*decoder)(StdArc(1, 1, StdArc::Weight::One(), 0));
    EXPECT_EQ(decoded.ilabel, ilabel);
    EXPECT_EQ(decoded.olabel, olabel);
    EXPECT_EQ(decoded.weight, weight);

    // Reusing a header with a previously populated arc type must clear it.
    EncodeTableHeader reused_hdr;
    reused_hdr.SetArcType(LogArc::Type());
    std::istringstream hdr_iss(oss.str());
    ASSERT_TRUE(reused_hdr.Read(hdr_iss, "deprecated_reuse"));
    EXPECT_TRUE(reused_hdr.ArcType().empty());
  }

  // Deprecated header with a negative size must fail in EncodeTableHeader::Read
  // directly (not only via EncodeTable::Read's size bound).
  {
    std::ostringstream oss;
    WriteType(oss, internal::kEncodeDeprecatedMagicNumber);
    const uint32_t flags = kEncodeLabels;
    WriteType(oss, flags);
    const int64_t bad_size = -1;
    WriteType(oss, bad_size);

    std::istringstream iss(oss.str());
    EncodeTableHeader hdr;
    EXPECT_FALSE(hdr.Read(iss, "deprecated_neg_size"));
    EXPECT_TRUE(iss.fail());
    EXPECT_FALSE(iss.eof());
  }
}

// Uses a full 4-byte non-matching magic number so ReadType succeeds and
// exercises the header switch default branch rather than an EOF failure.
TEST(EncodeReadTest, BadMagicHeaderFails) {
  std::ostringstream oss;
  const int32_t bad_magic = 0x12345678;
  WriteType(oss, bad_magic);

  std::istringstream iss(oss.str());
  EncodeTableHeader hdr;
  EXPECT_FALSE(hdr.Read(iss, "bad_magic"));
  EXPECT_TRUE(iss.fail());
  EXPECT_FALSE(iss.eof());
}

}  // namespace
}  // namespace fst
