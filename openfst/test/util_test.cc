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
// Tests STL serialization.

#include "openfst/lib/util.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <ios>
#include <istream>
#include <limits>
#include <list>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "absl/base/options.h"
#include "absl/container/flat_hash_map.h"
#include "absl/flags/flag.h"
#include "absl/flags/reflection.h"
#include "absl/strings/string_view.h"
#include "absl/types/span.h"

namespace fst {
namespace {

template <class T>
void WriteRead(const T& src, T* dst) {
  std::ostringstream out;
  WriteType(out, src);
  std::istringstream in(out.str());
  ReadType(in, dst);
}

TEST(WriteReadTest, Int) {
  int v = 0;
  WriteRead(1, &v);
  EXPECT_EQ(v, 1);
}

enum Enum { kZero, kOne };

TEST(WriteReadTest, Enum) {
  Enum v = kZero;
  WriteRead(kOne, &v);
  EXPECT_EQ(v, kOne);
}

enum class EnumClass { kZero, kOne };

TEST(WriteReadTest, EnumClass) {
  EnumClass v = EnumClass::kZero;
  WriteRead(EnumClass::kOne, &v);
  EXPECT_EQ(v, EnumClass::kOne);
}

TEST(WriteReadTest, MapIntVectorInt) {
  std::map<int, std::vector<int>> a, b;
  for (int i = 0; i < 32; ++i) {
    a[1 << i].push_back(i);
  }
  EXPECT_NE(a, b);
  WriteRead(a, &b);
  EXPECT_EQ(a, b);
}

TEST(WriteReadTest, VectorMapIntInt) {
  std::vector<std::map<int, int>> a, b;
  for (int i = 0; i < 32; ++i) {
    std::map<int, int> m;
    m[1 << i] = i;
    a.push_back(m);
  }
  EXPECT_NE(a, b);
  WriteRead(a, &b);
  EXPECT_EQ(a, b);
}

TEST(WriteReadTest, Array) {
  std::array<int32_t, 3> a{10, 20, 30}, b{0, 0, 0};
  EXPECT_NE(a, b);
  WriteRead(a, &b);
  EXPECT_EQ(a, b);
}

TEST(WriteReadTest, SpanBatchIO) {
  // Mutable and const spans of scalars.
  std::vector<int32_t> src = {10, -20, 30, 40};
  std::ostringstream out;
  WriteType(out, absl::MakeConstSpan(src));
  WriteType(out, absl::MakeSpan(src));
  // Empty spans are no-ops.
  WriteType(out, absl::Span<const int32_t>{});
  WriteType(out, absl::Span<int32_t>{});

  const std::string data = out.str();
  SpanInStream in(data);
  std::vector<int32_t> dst1(src.size(), 0);
  std::vector<int32_t> dst2(src.size(), 0);
  EXPECT_TRUE(static_cast<bool>(ReadType(in, absl::MakeSpan(dst1))));
  EXPECT_TRUE(static_cast<bool>(ReadType(in, absl::MakeSpan(dst2))));
  EXPECT_TRUE(static_cast<bool>(ReadType(in, absl::Span<int32_t>{})));
  EXPECT_EQ(dst1, src);
  EXPECT_EQ(dst2, src);

  // Enum span batch I/O.
  const std::array<EnumClass, 2> enum_src = {EnumClass::kOne, EnumClass::kZero};
  std::ostringstream enum_out;
  WriteType(enum_out, absl::MakeConstSpan(enum_src));
  const std::string enum_data = enum_out.str();
  SpanInStream enum_in(enum_data);
  std::array<EnumClass, 2> enum_dst = {EnumClass::kZero, EnumClass::kOne};
  EXPECT_TRUE(static_cast<bool>(ReadType(enum_in, absl::MakeSpan(enum_dst))));
  EXPECT_EQ(enum_dst, enum_src);

  // Oversized span counts exceeding std::streamsize fail before touching data.
  // `dummy` is never dereferenced because the size check short-circuits first.
  int32_t dummy = 0;
  constexpr size_t kOverflowCount =
      static_cast<size_t>(std::numeric_limits<std::streamsize>::max()) /
          sizeof(int32_t) +
      1;
  {
    std::ostringstream overflow_out;
    EXPECT_FALSE(static_cast<bool>(
        WriteType(overflow_out, absl::MakeConstSpan(&dummy, kOverflowCount))));
    EXPECT_TRUE(overflow_out.fail());
  }
  {
    SpanInStream overflow_in("abcd");
    EXPECT_FALSE(static_cast<bool>(
        ReadType(overflow_in, absl::MakeSpan(&dummy, kOverflowCount))));
    EXPECT_TRUE(overflow_in.fail());
  }
}

#if defined(GTEST_HAS_DEATH_TEST) &&                  \
    (!defined(NDEBUG) || ABSL_OPTION_HARDENED == 1 || \
     ABSL_OPTION_HARDENED == 2)
TEST(WriteReadDeathTest, NullPointerWithNonZeroCountAborts) {
  std::ostringstream out;
  EXPECT_DEATH((void)WriteType(out, 1, static_cast<const int32_t*>(nullptr)),
               "");
  EXPECT_DEATH((void)WriteType(out, absl::Span<const int32_t>(nullptr, 1)), "");
  std::istringstream in("abcd");
  EXPECT_DEATH((void)ReadType(in, 1, static_cast<int32_t*>(nullptr)), "");
  EXPECT_DEATH((void)ReadType(in, absl::Span<int32_t>(nullptr, 1)), "");
}
#endif

TEST(WriteReadTest, List) {
  std::list<int> a{10, 20, 30}, b;
  EXPECT_NE(a, b);
  WriteRead(a, &b);
  EXPECT_EQ(a, b);
}

TEST(WriteReadTest, Set) {
  std::set<int> a{10, 20, 30}, b;
  EXPECT_NE(a, b);
  WriteRead(a, &b);
  EXPECT_EQ(a, b);
}

TEST(WriteReadTest, UnorderedSet) {
  std::unordered_set<int> a{10, 20, 30}, b;
  EXPECT_NE(a, b);
  WriteRead(a, &b);
  EXPECT_EQ(a, b);
}

TEST(WriteReadTest, UnorderedMap) {
  std::unordered_map<int, int> a{{1, 10}, {2, 20}}, b;
  EXPECT_NE(a, b);
  WriteRead(a, &b);
  EXPECT_EQ(a, b);
}

TEST(WriteReadTest, FlatHashMap) {
  absl::flat_hash_map<int, int> a{{1, 10}, {2, 20}}, b;
  EXPECT_NE(a, b);
  WriteRead(a, &b);
  EXPECT_EQ(a, b);
}

// Verifies empty and multi-chunk (>1 MiB) strings round-trip through WriteType
// and ReadType.
TEST(WriteReadTest, StringEmptyAndMultiChunkRoundTrip) {
  {
    std::ostringstream out;
    WriteType(out, absl::string_view{});
    const std::string data = out.str();
    SpanInStream in(data);
    std::string dst = "stale";
    EXPECT_TRUE(static_cast<bool>(ReadType(in, &dst)));
    EXPECT_TRUE(dst.empty());
  }
  {
    // Exceeds the chunk size in ReadType(istream&, string*).
    std::string large(internal::kMaxReadChunkBytes + 12345, '\0');
    for (size_t i = 0; i < large.size(); ++i) {
      large[i] = static_cast<char>(i * 31 + 7);
    }
    std::ostringstream out;
    WriteType(out, large);
    const std::string data = out.str();
    SpanInStream in(data);
    std::string dst;
    EXPECT_TRUE(static_cast<bool>(ReadType(in, &dst)));
    EXPECT_EQ(dst, large);
  }
}

// Verifies negative, huge, and mid-chunk truncated string lengths fail without
// allocating the full header length or leaving partial data in the output.
TEST(WriteReadTest, NegativeAndTruncatedHugeStringLengthsFail) {
  for (const int32_t bad_len :
       {int32_t{-1}, std::numeric_limits<int32_t>::min(),
        std::numeric_limits<int32_t>::max()}) {
    std::ostringstream out;
    WriteType(out, bad_len);
    const std::string data = out.str();
    SpanInStream in(data);
    std::string s = "stale";
    EXPECT_FALSE(static_cast<bool>(ReadType(in, &s)));
    EXPECT_EQ(in.eof(),
              bad_len > 0 && static_cast<size_t>(bad_len) <= s.max_size());
    EXPECT_TRUE(s.empty());
    EXPECT_LE(s.capacity(), 2 * internal::kMaxReadChunkBytes);
  }

  // First chunk succeeds; second chunk hits EOF.
  std::ostringstream out;
  WriteType(out, static_cast<int32_t>(internal::kMaxReadChunkBytes + 100));
  const std::string partial(internal::kMaxReadChunkBytes + 10, 'x');
  out.write(partial.data(), partial.size());
  const std::string data = out.str();
  SpanInStream in(data);
  std::string s = "stale";
  EXPECT_FALSE(static_cast<bool>(ReadType(in, &s)));
  EXPECT_TRUE(in.eof());
  EXPECT_TRUE(s.empty());
}

// Verifies empty containers (n == 0) round-trip cleanly through both scalar
// vector and generic container ReadType paths.
TEST(WriteReadTest, EmptyContainersRoundTrip) {
  {
    std::ostringstream out;
    WriteType(out, std::vector<int32_t>{});
    const std::string data = out.str();
    SpanInStream in(data);
    std::vector<int32_t> dst = {1, 2, 3};
    EXPECT_TRUE(static_cast<bool>(ReadType(in, &dst)));
    EXPECT_TRUE(dst.empty());
  }
  {
    std::ostringstream out;
    WriteType(out, std::list<int32_t>{});
    const std::string data = out.str();
    SpanInStream in(data);
    std::list<int32_t> dst = {1, 2, 3};
    EXPECT_TRUE(static_cast<bool>(ReadType(in, &dst)));
    EXPECT_TRUE(dst.empty());
  }
}

// Verifies scalar vectors larger than the chunk size round-trip cleanly.
TEST(WriteReadTest, LargeScalarVectorMultiChunk) {
  // Exceeds the chunk size in ReadVectorType.
  std::vector<int32_t> a(internal::kMaxReadChunkBytes / sizeof(int32_t) + 1000);
  std::vector<int32_t> b;
  for (int32_t i = 0; i < static_cast<int32_t>(a.size()); ++i) {
    a[i] = i * 3 + 1;
  }
  WriteRead(a, &b);
  EXPECT_EQ(a, b);
}

template <class C>
void ExpectCorruptCountFails(int64_t bad_count, bool expect_eof) {
  std::ostringstream out;
  WriteType(out, bad_count);
  const std::string data = out.str();
  SpanInStream in(data);
  C c;
  EXPECT_FALSE(static_cast<bool>(ReadType(in, &c)));
  EXPECT_EQ(in.eof(), expect_eof);
  EXPECT_TRUE(c.empty());
}

template <class C>
void ExpectCorruptCountsFail() {
  ExpectCorruptCountFails<C>(int64_t{-1}, /*expect_eof=*/false);
  ExpectCorruptCountFails<C>(std::numeric_limits<int64_t>::max(),
                             /*expect_eof=*/false);
  const int64_t huge_in_range = static_cast<int64_t>(
      std::min<uint64_t>(C().max_size(), uint64_t{1} << 50));
  ExpectCorruptCountFails<C>(huge_in_range, /*expect_eof=*/true);
}

// Verifies negative, overflowing, and huge truncated container counts fail
// cleanly across all supported container ReadType overloads.
TEST(WriteReadTest, NegativeAndTruncatedHugeContainerCountsFail) {
  ExpectCorruptCountsFail<std::vector<int32_t>>();
  ExpectCorruptCountsFail<std::vector<std::string>>();
  ExpectCorruptCountsFail<std::list<int32_t>>();
  ExpectCorruptCountsFail<std::set<int32_t>>();
  ExpectCorruptCountsFail<std::map<int32_t, int32_t>>();
  ExpectCorruptCountsFail<std::unordered_set<int32_t>>();
  ExpectCorruptCountsFail<std::unordered_map<int32_t, int32_t>>();
  ExpectCorruptCountsFail<absl::flat_hash_map<int32_t, int32_t>>();
}

// Verifies short reads stop early and leave the output container empty across
// both scalar vector and generic container ReadType paths.
TEST(WriteReadTest, TruncatedContainerStopsOnFirstFailedElement) {
  std::ostringstream out;
  WriteType(out, int64_t{1000});
  WriteType(out, int32_t{42});
  const std::string data = out.str();

  {
    SpanInStream in(data);
    std::vector<int32_t> c;
    EXPECT_FALSE(static_cast<bool>(ReadType(in, &c)));
    EXPECT_TRUE(in.eof());
    EXPECT_TRUE(c.empty());
  }
  {
    SpanInStream in(data);
    std::list<int32_t> c;
    EXPECT_FALSE(static_cast<bool>(ReadType(in, &c)));
    EXPECT_TRUE(in.eof());
    EXPECT_TRUE(c.empty());
  }
  {
    SpanInStream in(data);
    absl::flat_hash_map<int32_t, int32_t> c;
    EXPECT_FALSE(static_cast<bool>(ReadType(in, &c)));
    EXPECT_TRUE(in.eof());
    EXPECT_TRUE(c.empty());
  }
}

// Verifies that ReadType on std::pair (both mutable and const-first, as used by
// associative containers) does not read `second` after reading `first` fails.
TEST(WriteReadTest, PairReadShortCircuitsOnFirstFailure) {
  struct UnreachableRead {
    std::istream& Read(std::istream& strm) {
      ADD_FAILURE() << "Read() should not be called after stream failure";
      return strm;
    }
  };

  {
    std::ostringstream out;
    WriteType(out, int32_t{-1});  // Corrupt negative string length for `first`.
    const std::string data = out.str();
    SpanInStream in(data);
    std::pair<std::string, UnreachableRead> p;
    EXPECT_FALSE(static_cast<bool>(ReadType(in, &p)));
  }
  {
    std::ostringstream out;
    WriteType(out, int64_t{1});   // One map entry.
    WriteType(out, int32_t{-1});  // Corrupt negative string length for key.
    const std::string data = out.str();
    SpanInStream in(data);
    std::map<std::string, UnreachableRead> m;
    EXPECT_FALSE(static_cast<bool>(ReadType(in, &m)));
    EXPECT_TRUE(m.empty());
  }
}

TEST(CompactSetTest, DefaultConstructor) {
  CompactSet<int, -1> values;
  EXPECT_TRUE(values.Begin() == values.End());
  EXPECT_EQ(values.LowerBound(), -1);
  EXPECT_EQ(values.UpperBound(), -1);
}

TEST(CompactSetTest, InsertAndMember) {
  CompactSet<int, -1> values;
  values.Insert(5);
  EXPECT_FALSE(values.Begin() == values.End());
  EXPECT_TRUE(values.Member(5));
  EXPECT_FALSE(values.Member(4));
  EXPECT_EQ(values.LowerBound(), 5);
  EXPECT_EQ(values.UpperBound(), 5);

  values.Insert(3);
  EXPECT_TRUE(values.Member(3));
  EXPECT_EQ(values.LowerBound(), 3);
  EXPECT_EQ(values.UpperBound(), 5);

  values.Insert(7);
  EXPECT_TRUE(values.Member(7));
  EXPECT_EQ(values.LowerBound(), 3);
  EXPECT_EQ(values.UpperBound(), 7);
}

TEST(CompactSetTest, Find) {
  CompactSet<int, -1> values;
  values.Insert(5);
  auto it = values.Find(5);
  EXPECT_NE(it, values.End());
  EXPECT_EQ(*it, 5);

  it = values.Find(4);
  EXPECT_EQ(it, values.End());
}

TEST(CompactSetTest, Erase) {
  CompactSet<int, -1> values;
  values.Insert(3);
  values.Insert(5);
  values.Insert(7);

  values.Erase(3);
  EXPECT_FALSE(values.Member(3));
  EXPECT_EQ(values.LowerBound(), 4);

  values.Erase(7);
  EXPECT_FALSE(values.Member(7));
  EXPECT_EQ(values.UpperBound(), 6);

  values.Erase(5);
  EXPECT_FALSE(values.Member(5));
  EXPECT_EQ(values.LowerBound(), -1);
  EXPECT_EQ(values.UpperBound(), -1);
}

TEST(CompactSetTest, Clear) {
  CompactSet<int, -1> values;
  values.Insert(3);
  values.Insert(5);
  values.Clear();
  EXPECT_TRUE(values.Begin() == values.End());
  EXPECT_EQ(values.LowerBound(), -1);
  EXPECT_EQ(values.UpperBound(), -1);
}

TEST(CompactSetTest, DenseRange) {
  CompactSet<int, -1> values;
  values.Insert(3);
  values.Insert(4);
  values.Insert(5);
  EXPECT_TRUE(values.Member(3));
  EXPECT_TRUE(values.Member(4));
  EXPECT_TRUE(values.Member(5));
  EXPECT_FALSE(values.Member(2));
  EXPECT_FALSE(values.Member(6));
}

TEST(SpanInStreamTest, EmptyStream) {
  SpanInStream in(absl::string_view(""));
  EXPECT_EQ(in.tellg(), 0);
  EXPECT_EQ(in.get(), std::char_traits<char>::eof());
  EXPECT_TRUE(in.eof());
  EXPECT_TRUE(in.fail());
  EXPECT_EQ(in.rdbuf()->in_avail(), 0);
}

TEST(SpanInStreamTest, FormattedReading) {
  SpanInStream in("hello 42 3.14");
  std::string word;
  int integer_val = 0;
  double float_val = 0.0;
  in >> word >> integer_val >> float_val;
  EXPECT_EQ(word, "hello");
  EXPECT_EQ(integer_val, 42);
  EXPECT_DOUBLE_EQ(float_val, 3.14);
}

TEST(SpanInStreamTest, BulkRead) {
  const std::string data = "abcdefghijklmnopqrstuvwxyz";
  SpanInStream in(data);
  char buf[11] = {};

  in.read(buf, 10);
  EXPECT_EQ(in.gcount(), 10);
  buf[10] = '\0';
  EXPECT_STREQ(buf, "abcdefghij");

  in.read(buf, 10);
  EXPECT_EQ(in.gcount(), 10);
  buf[10] = '\0';
  EXPECT_STREQ(buf, "klmnopqrst");

  in.read(buf, 10);
  EXPECT_EQ(in.gcount(), 6);
  buf[6] = '\0';
  EXPECT_STREQ(buf, "uvwxyz");
  EXPECT_TRUE(in.eof());
  EXPECT_TRUE(in.fail());
}

TEST(SpanInStreamTest, Seeking) {
  SpanInStream in("0123456789");
  EXPECT_EQ(in.tellg(), 0);

  in.seekg(5, std::ios_base::beg);
  EXPECT_EQ(in.tellg(), 5);
  EXPECT_EQ(in.get(), '5');

  in.seekg(2, std::ios_base::cur);
  EXPECT_EQ(in.tellg(), 8);
  EXPECT_EQ(in.get(), '8');

  in.seekg(-3, std::ios_base::end);
  EXPECT_EQ(in.tellg(), 7);
  EXPECT_EQ(in.get(), '7');

  // Seek out of bounds sets failbit without out-of-bounds pointer arithmetic.
  in.seekg(-1, std::ios_base::beg);
  EXPECT_TRUE(in.fail());
  in.clear();

  in.seekg(20, std::ios_base::beg);
  EXPECT_TRUE(in.fail());
  in.clear();

  in.seekg(std::numeric_limits<std::streamoff>::min(), std::ios_base::cur);
  EXPECT_TRUE(in.fail());
  in.clear();

  in.seekg(std::numeric_limits<std::streamoff>::max(), std::ios_base::cur);
  EXPECT_TRUE(in.fail());
  in.clear();

  in.seekg(std::numeric_limits<std::streamoff>::max(), std::ios_base::end);
  EXPECT_TRUE(in.fail());
  in.clear();

  in.seekg(0, std::ios_base::end);
  EXPECT_EQ(in.tellg(), 10);
  in.seekg(-10, std::ios_base::end);
  EXPECT_EQ(in.tellg(), 0);
  EXPECT_EQ(in.get(), '0');

  // Empty null-backed span accepts seek to 0 and rejects non-zero offsets.
  SpanInStream empty(absl::Span<const char>{});
  empty.seekg(0, std::ios_base::beg);
  EXPECT_FALSE(empty.fail());
  EXPECT_EQ(empty.tellg(), 0);
  empty.seekg(1, std::ios_base::beg);
  EXPECT_TRUE(empty.fail());
}

#if defined(GTEST_HAS_DEATH_TEST) &&                  \
    (!defined(NDEBUG) || ABSL_OPTION_HARDENED == 1 || \
     ABSL_OPTION_HARDENED == 2)
TEST(SpanInStreamDeathTest, NullPointerWithNonZeroSizeAborts) {
  EXPECT_DEATH((void)SpanInStream(absl::Span<const char>(nullptr, 5)), "");
}
#endif

TEST(SpanInStreamTest, UngetAndPutback) {
  SpanInStream in("abc");
  EXPECT_EQ(in.get(), 'a');
  in.unget();
  EXPECT_EQ(in.get(), 'a');
  EXPECT_EQ(in.get(), 'b');
  in.putback('b');
  EXPECT_EQ(in.get(), 'b');
  EXPECT_EQ(in.get(), 'c');
  EXPECT_EQ(in.get(), std::char_traits<char>::eof());
}

TEST(SpanInStreamTest, SpanCharAndUint8) {
  const std::vector<char> chars = {'t', 'e', 's', 't'};
  SpanInStream in_chars(absl::MakeConstSpan(chars));
  std::string s;
  in_chars >> s;
  EXPECT_EQ(s, "test");

  const std::vector<uint8_t> bytes = {'b', 'y', 't', 'e', 's'};
  SpanInStream in_bytes(absl::MakeConstSpan(bytes));
  std::string b;
  in_bytes >> b;
  EXPECT_EQ(b, "bytes");
}

TEST(SpanInStreamTest, OpenFstReadTypeIntegration) {
  std::ostringstream out;
  const int32_t orig_val = 12345;
  const std::string orig_str = "openfst_zero_copy";
  WriteType(out, orig_val);
  WriteType(out, orig_str);

  const std::string serialized = out.str();
  SpanInStream in(serialized);
  int32_t read_val = 0;
  std::string read_str;
  ReadType(in, &read_val);
  ReadType(in, &read_str);

  EXPECT_EQ(read_val, orig_val);
  EXPECT_EQ(read_str, orig_str);
}

struct DummyWeight {
  float value = 0.0f;

  static DummyWeight NoWeight() { return DummyWeight{-1.0f}; }

  friend std::istream& operator>>(std::istream& is, DummyWeight& w) {
    return is >> w.value;
  }
};

TEST(StrToWeightTest, ValidWeight) {
  DummyWeight w = StrToWeight<DummyWeight>("1.5");
  EXPECT_FLOAT_EQ(w.value, 1.5f);
}

TEST(StrToWeightTest, NegativeWeight) {
  DummyWeight w = StrToWeight<DummyWeight>("-2.25");
  EXPECT_FLOAT_EQ(w.value, -2.25f);
}

TEST(StrToWeightTest, InvalidWeight) {
  const absl::FlagSaver fs;
  absl::SetFlag(&FLAGS_fst_error_fatal, false);
  DummyWeight w = StrToWeight<DummyWeight>("not_a_number");
  EXPECT_FLOAT_EQ(w.value, -1.0f);
}

}  // namespace
}  // namespace fst
