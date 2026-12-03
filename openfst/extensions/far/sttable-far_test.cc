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

#include <cstdint>
#include <fstream>
#include <ios>
#include <limits>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "openfst/compat/file_path.h"
#include "gmock/gmock.h"
#include "gtest/gtest.h"
#include "absl/flags/flag.h"
#include "openfst/extensions/far/far-class.h"
#include "openfst/extensions/far/far-test-base.h"
#include "openfst/extensions/far/far-type.h"
#include "openfst/extensions/far/sttable-far-reader.h"
#include "openfst/extensions/far/sttable-far-writer.h"
#include "openfst/extensions/far/sttable.h"
#include "openfst/lib/arc.h"
#include "openfst/lib/const-fst.h"
#include "openfst/lib/equal.h"
#include "openfst/lib/fst.h"
#include "openfst/lib/util.h"
#include "openfst/lib/vector-fst.h"
#include "openfst/script/fst-class.h"
#include "openfst/compat/status_matchers.h"

using ::testing::IsNull;

namespace fst {
namespace {

TEST_F(FarTest, STTableStdoutUnsupported) {
  std::unique_ptr<STTableFarWriter<LogArc>> writer(
      STTableFarWriter<LogArc>::Create(""));
  EXPECT_THAT(writer, IsNull());

  auto writer_class =
      script::FarWriterClass::Create("", "log", FarType::STTABLE);
  EXPECT_THAT(writer_class, IsNull());
}

TEST_F(FarTest, STTableNoFar) {
  absl::SetFlag(&FLAGS_fst_error_fatal, false);
  std::unique_ptr<STTableFarReader<LogArc>> reader(
      STTableFarReader<LogArc>::Open(
          JoinPath(::testing::TempDir(), "not_found.far")));
  EXPECT_THAT(reader, IsNull());
}

TEST_F(FarTest, STTableFar) {
  std::unique_ptr<STTableFarWriter<LogArc>> writer(
      STTableFarWriter<LogArc>::Create(
          JoinPath(::testing::TempDir(), "test1.far")));
  writer->Add("1", *fst1_);
  writer->Add("2", *fst2_);
  writer->Add("3", *fst3_);
  writer.reset();

  ABSL_ASSERT_OK_AND_ASSIGN(
      std::unique_ptr<STTableFarReader<LogArc>> reader,
      STTableFarReader<LogArc>::OpenWithStatus(
          JoinPath(::testing::TempDir(), "test1.far")));
  for (auto i = 0; i < 2; ++i) {
    if (i) reader->Reset();
    ASSERT_FALSE(reader->Done());
    ASSERT_EQ(reader->GetKey(), "1");
    ASSERT_TRUE(Equal(*(reader->GetFst()), *fst1_));
    reader->Next();
    ASSERT_FALSE(reader->Done());
    ASSERT_EQ(reader->GetKey(), "2");
    ASSERT_TRUE(Equal(*(reader->GetFst()), *fst2_));
    reader->Next();
    ASSERT_FALSE(reader->Done());
    ASSERT_EQ(reader->GetKey(), "3");
    ASSERT_TRUE(Equal(*(reader->GetFst()), *fst3_));
    reader->Next();
    ASSERT_TRUE(reader->Done());
  }
  EXPECT_TRUE(reader->Find("2"));
  ASSERT_FALSE(reader->Done());
  ASSERT_EQ(reader->GetKey(), "2");
  ASSERT_TRUE(Equal(*(reader->GetFst()), *fst2_));
  ASSERT_FALSE(reader->Done());

  writer.reset(STTableFarWriter<LogArc>::Create(
      JoinPath(::testing::TempDir(), "test2.far")));
  writer->Add("10", *fst3_);
  writer->Add("20", *fst1_);
  writer->Add("30", *fst2_);
  writer.reset();

  std::vector<std::string> sources;
  sources.push_back(JoinPath(::testing::TempDir(), "test1.far"));
  sources.push_back(JoinPath(::testing::TempDir(), "test2.far"));
  reader.reset(STTableFarReader<LogArc>::Open(sources));
  for (auto i = 0; i < 2; ++i) {
    if (i) reader->Reset();
    ASSERT_FALSE(reader->Done());
    ASSERT_EQ(reader->GetKey(), "1");
    ASSERT_TRUE(Equal(*(reader->GetFst()), *fst1_));
    reader->Next();
    ASSERT_FALSE(reader->Done());
    ASSERT_EQ(reader->GetKey(), "10");
    ASSERT_TRUE(Equal(*(reader->GetFst()), *fst3_));
    reader->Next();
    ASSERT_FALSE(reader->Done());
    ASSERT_EQ(reader->GetKey(), "2");
    ASSERT_TRUE(Equal(*(reader->GetFst()), *fst2_));
    reader->Next();
    ASSERT_FALSE(reader->Done());
    ASSERT_EQ(reader->GetKey(), "20");
    ASSERT_TRUE(Equal(*(reader->GetFst()), *fst1_));
    reader->Next();
    ASSERT_FALSE(reader->Done());
    ASSERT_EQ(reader->GetKey(), "3");
    ASSERT_TRUE(Equal(*(reader->GetFst()), *fst3_));
    reader->Next();
    ASSERT_FALSE(reader->Done());
    ASSERT_EQ(reader->GetKey(), "30");
    ASSERT_TRUE(Equal(*(reader->GetFst()), *fst2_));
    reader->Next();
    ASSERT_TRUE(reader->Done());
  }
  EXPECT_TRUE(reader->Find("2"));
  ASSERT_FALSE(reader->Done());
  ASSERT_EQ(reader->GetKey(), "2");
  ASSERT_TRUE(Equal(*(reader->GetFst()), *fst2_));
  ASSERT_FALSE(reader->Done());

  // Try again with a non-existent FAR at the end.
  absl::SetFlag(&FLAGS_fst_error_fatal, false);
  sources.push_back(JoinPath(::testing::TempDir(), "not_found.far"));
  reader.reset(STTableFarReader<LogArc>::Open(sources));
  EXPECT_THAT(reader, IsNull());

  // Try again with a non-existent FAR at the beginning.
  sources.pop_back();
  sources.insert(sources.begin(),
                 JoinPath(::testing::TempDir(), "not_found.far"));
  reader.reset(STTableFarReader<LogArc>::Open(sources));
  EXPECT_THAT(reader, IsNull());
}

TEST_F(FarTest, STTableEmptyFar) {
  std::unique_ptr<STTableFarWriter<LogArc>> writer(
      STTableFarWriter<LogArc>::Create(
          JoinPath(::testing::TempDir(), "empty.far")));
  writer.reset();

  std::unique_ptr<STTableFarReader<LogArc>> reader(
      STTableFarReader<LogArc>::Open(
          JoinPath(::testing::TempDir(), "empty.far")));
  ASSERT_FALSE(reader->Error());
  ASSERT_FALSE(reader->Find("foo"));
  ASSERT_TRUE(reader->Done());

  // Nothing changes after Reset().
  reader->Reset();
  ASSERT_FALSE(reader->Error());
  ASSERT_FALSE(reader->Find("foo"));
  ASSERT_TRUE(reader->Done());
}

// `Find` skips sources whose keys are all less than the key, lands on the
// first of several equal keys, and leaves the reader `Done()` when no source
// has a key at or after it.
TEST_F(FarTest, STTableFindPastLastKey) {
  const std::string far1 =
      JoinPath(::testing::TempDir(), "find_past_last_key1.far");
  const std::string far2 =
      JoinPath(::testing::TempDir(), "find_past_last_key2.far");
  std::unique_ptr<STTableFarWriter<LogArc>> writer(
      STTableFarWriter<LogArc>::Create(far1));
  writer->Add("1", *fst1_);
  writer->Add("2", *fst2_);
  writer->Add("3", *fst3_);
  writer.reset(STTableFarWriter<LogArc>::Create(far2));
  writer->Add("10", *fst3_);
  writer->Add("20", *fst1_);
  writer->Add("20", *fst3_);  // Duplicate key.
  writer->Add("30", *fst2_);
  writer.reset();

  // Single source: every key is less than "4".
  ABSL_ASSERT_OK_AND_ASSIGN(std::unique_ptr<STTableFarReader<LogArc>> reader,
                            STTableFarReader<LogArc>::OpenWithStatus(far1));
  EXPECT_FALSE(reader->Find("4"));
  EXPECT_TRUE(reader->Done());
  EXPECT_FALSE(reader->Error());
  EXPECT_TRUE(reader->Find("3"));
  ASSERT_FALSE(reader->Done());
  EXPECT_EQ(reader->GetKey(), "3");
  EXPECT_TRUE(Equal(*reader->GetFst(), *fst3_));

  // Multiple sources: "30" is only in the second FAR, and every key in the
  // first FAR is less than it.
  reader.reset(
      STTableFarReader<LogArc>::Open(std::vector<std::string>{far1, far2}));
  ASSERT_NE(reader, nullptr);
  // Finds the first of several equal keys.
  EXPECT_TRUE(reader->Find("20"));
  ASSERT_FALSE(reader->Done());
  EXPECT_TRUE(Equal(*reader->GetFst(), *fst1_));
  EXPECT_TRUE(reader->Find("30"));
  ASSERT_FALSE(reader->Done());
  EXPECT_EQ(reader->GetKey(), "30");
  EXPECT_TRUE(Equal(*reader->GetFst(), *fst2_));
  reader->Next();
  EXPECT_TRUE(reader->Done());

  // No source has a key at or after "4".
  EXPECT_FALSE(reader->Find("4"));
  EXPECT_TRUE(reader->Done());
  EXPECT_FALSE(reader->Error());

  // Reset() restores full iteration after an unsuccessful Find().
  reader->Reset();
  ASSERT_FALSE(reader->Done());
  EXPECT_EQ(reader->GetKey(), "1");
}

TEST_F(FarTest, STTableReaderCorruptNumEntries) {
  std::ostringstream ostrm;
  EXPECT_TRUE(WriteType(ostrm, kSTTableMagicNumber));
  EXPECT_TRUE(WriteType(ostrm, kSTTableFileVersion));

  // Write a large num_entries at the end.
  const int64_t num_entries = 1000;
  EXPECT_TRUE(WriteType(ostrm, num_entries));

  const std::string data = ostrm.str();

  const std::string filename =
      JoinPath(::testing::TempDir(), "corrupt.far");
  std::ofstream ofstrm(filename, std::ios_base::binary);
  ofstrm << data;
  ofstrm.close();

  auto status_or = STTableFarReader<LogArc>::OpenWithStatus(filename);
  EXPECT_FALSE(status_or.ok());
  EXPECT_THAT(status_or.status().message(),
              ::testing::HasSubstr("too small for"));
}

TEST_F(FarTest, STTableReaderNegativeNumEntries) {
  std::ostringstream ostrm;
  EXPECT_TRUE(WriteType(ostrm, kSTTableMagicNumber));
  EXPECT_TRUE(WriteType(ostrm, kSTTableFileVersion));

  // Write a negative num_entries at the end.
  const int64_t num_entries = -1;
  EXPECT_TRUE(WriteType(ostrm, num_entries));

  const std::string data = ostrm.str();

  const std::string filename =
      JoinPath(::testing::TempDir(), "negative_entries.far");
  std::ofstream ofstrm(filename, std::ios_base::binary);
  ofstrm << data;
  ofstrm.close();

  auto status_or = STTableFarReader<LogArc>::OpenWithStatus(filename);
  EXPECT_FALSE(status_or.ok());
  EXPECT_THAT(status_or.status().message(),
              ::testing::HasSubstr("negative number of entries"));
}

TEST_F(FarTest, STTableReaderOverflowNumEntries) {
  std::ostringstream ostrm;
  EXPECT_TRUE(WriteType(ostrm, kSTTableMagicNumber));
  EXPECT_TRUE(WriteType(ostrm, kSTTableFileVersion));

  // Write a num_entries that causes signed integer overflow when computing
  // offset.
  const int64_t num_entries = std::numeric_limits<int64_t>::max();
  EXPECT_TRUE(WriteType(ostrm, num_entries));

  const std::string data = ostrm.str();

  const std::string filename =
      JoinPath(::testing::TempDir(), "overflow_entries.far");
  std::ofstream ofstrm(filename, std::ios_base::binary);
  ofstrm << data;
  ofstrm.close();

  auto status_or = STTableFarReader<LogArc>::OpenWithStatus(filename);
  EXPECT_FALSE(status_or.ok());
  EXPECT_THAT(status_or.status().message(),
              ::testing::HasSubstr("too small for"));
}

// An entry that fails to load (here, an FST of an unregistered type) puts the
// reader in an error state, so `Find` must not report its key as found.
TEST_F(FarTest, STTableFindUnreadableEntry) {
  std::ostringstream ostrm;
  EXPECT_TRUE(WriteType(ostrm, kSTTableMagicNumber));
  EXPECT_TRUE(WriteType(ostrm, kSTTableFileVersion));
  std::vector<int64_t> positions;
  positions.push_back(ostrm.tellp());
  EXPECT_TRUE(WriteType(ostrm, std::string("1")));
  EXPECT_TRUE(fst1_->Write(ostrm, FstWriteOptions("1")));
  positions.push_back(ostrm.tellp());
  EXPECT_TRUE(WriteType(ostrm, std::string("2")));
  FstHeader header;
  header.SetFstType("unregistered");
  header.SetArcType(LogArc::Type());
  EXPECT_TRUE(header.Write(ostrm, "2"));
  EXPECT_TRUE(WriteType(ostrm, positions));
  EXPECT_TRUE(WriteType(ostrm, static_cast<int64_t>(positions.size())));

  const std::string filename =
      JoinPath(::testing::TempDir(), "unreadable_entry.far");
  std::ofstream ofstrm(filename, std::ios_base::binary);
  ofstrm << ostrm.str();
  ofstrm.close();

  ABSL_ASSERT_OK_AND_ASSIGN(std::unique_ptr<STTableFarReader<LogArc>> reader,
                            STTableFarReader<LogArc>::OpenWithStatus(filename));
  ASSERT_FALSE(reader->Error());
  EXPECT_FALSE(reader->Find("2"));
  EXPECT_TRUE(reader->Error());
  EXPECT_TRUE(reader->Done());
}

// Checks that `FarReaderClass::GetFstClass()` wraps mutable FST entries in
// `MutableFstClass`, immutable entries in base `FstClass`, and returns null on
// an empty archive.
TEST_F(FarTest, FarReaderClassGetFstClassDynamicType) {
  const std::string far_path =
      JoinPath(::testing::TempDir(), "dynamic_type.far");
  const VectorFst<LogArc> vfst(*fst1_);
  const ConstFst<LogArc> cfst(*fst2_);
  {
    std::unique_ptr<STTableFarWriter<LogArc>> writer(
        STTableFarWriter<LogArc>::Create(far_path));
    ASSERT_NE(writer, nullptr);
    writer->Add("1_const", cfst);
    writer->Add("2_vector", vfst);
  }

  std::unique_ptr<script::FarReaderClass> reader =
      script::FarReaderClass::Open(far_path);
  ASSERT_NE(reader, nullptr);
  ASSERT_FALSE(reader->Done());
  EXPECT_EQ(reader->GetKey(), "1_const");
  const script::FstClass* const_entry = reader->GetFstClass();
  ASSERT_NE(const_entry, nullptr);
  EXPECT_EQ(dynamic_cast<const script::MutableFstClass*>(const_entry), nullptr);

  reader->Next();
  ASSERT_FALSE(reader->Done());
  EXPECT_EQ(reader->GetKey(), "2_vector");
  const script::FstClass* mutable_entry = reader->GetFstClass();
  ASSERT_NE(mutable_entry, nullptr);
  EXPECT_NE(dynamic_cast<const script::MutableFstClass*>(mutable_entry),
            nullptr);

  // Advancing past the last entry leaves the reader Done(); GetFstClass() must
  // return null rather than the previous entry.
  reader->Next();
  ASSERT_TRUE(reader->Done());
  EXPECT_THAT(reader->GetFstClass(), IsNull());

  // An empty FAR has no current entry; GetFstClass() should return null rather
  // than dereferencing null.
  const std::string empty_path =
      JoinPath(::testing::TempDir(), "empty_class.far");
  {
    std::unique_ptr<STTableFarWriter<LogArc>> writer(
        STTableFarWriter<LogArc>::Create(empty_path));
    ASSERT_NE(writer, nullptr);
  }
  std::unique_ptr<script::FarReaderClass> empty_reader =
      script::FarReaderClass::Open(empty_path);
  ASSERT_NE(empty_reader, nullptr);
  ASSERT_TRUE(empty_reader->Done());
  EXPECT_THAT(empty_reader->GetFstClass(), IsNull());
}

}  // namespace
}  // namespace fst
