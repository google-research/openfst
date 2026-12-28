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
// Unit tests for bidirectional mapping tables (BiTable).

#include "openfst/lib/bi-table.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <string>
#include <type_traits>

#include "gtest/gtest.h"
#include "absl/base/options.h"
#include "absl/hash/hash.h"

namespace fst {
namespace {

TEST(BiTableTest, HashBiTableBasic) {
  HashBiTable<int, std::string> table;
  EXPECT_EQ(table.Size(), 0);

  // Find without insert should return -1 when missing.
  EXPECT_EQ(table.FindId("foo", false), -1);

  // Find with insert.
  const int id_foo = table.FindId("foo", true);
  EXPECT_EQ(id_foo, 0);
  EXPECT_EQ(table.Size(), 1);
  EXPECT_EQ(table.FindEntry(id_foo), "foo");

  const int id_bar = table.FindId("bar", true);
  EXPECT_EQ(id_bar, 1);
  EXPECT_EQ(table.Size(), 2);
  EXPECT_EQ(table.FindEntry(id_bar), "bar");

  // Re-finding existing entry without insert or with insert gives same ID.
  EXPECT_EQ(table.FindId("foo", false), id_foo);
  EXPECT_EQ(table.FindId("foo", true), id_foo);
  EXPECT_EQ(table.Size(), 2);

  // Copy constructor test.
  HashBiTable<int, std::string> copy(table);
  EXPECT_EQ(copy.Size(), 2);
  EXPECT_EQ(copy.FindId("foo", false), id_foo);
  EXPECT_EQ(copy.FindId("bar", false), id_bar);
  EXPECT_EQ(copy.FindEntry(id_foo), "foo");

  // Clear test.
  table.Clear();
  EXPECT_EQ(table.Size(), 0);
  EXPECT_EQ(table.FindId("foo", false), -1);
}

template <HSType hs_type>
void TestCompactHashBiTable() {
  using Table = CompactHashBiTable<int, std::string, absl::Hash<std::string>,
                                   std::equal_to<std::string>, hs_type>;
  Table table;
  EXPECT_EQ(table.Size(), 0);
  EXPECT_EQ(table.FindId("foo", false), Table::kNoId);

  const int id_foo = table.FindId("foo", true);
  EXPECT_EQ(id_foo, 0);
  EXPECT_EQ(table.Size(), 1);
  EXPECT_EQ(table.FindEntry(id_foo), "foo");

  const int id_bar = table.FindId("bar", true);
  EXPECT_EQ(id_bar, 1);
  EXPECT_EQ(table.Size(), 2);
  EXPECT_EQ(table.FindEntry(id_bar), "bar");

  EXPECT_EQ(table.FindId("foo", false), id_foo);
  EXPECT_EQ(table.FindId("foo", true), id_foo);
  EXPECT_EQ(table.Size(), 2);

  Table copy(table);
  EXPECT_EQ(copy.Size(), 2);
  EXPECT_EQ(copy.FindId("foo", false), id_foo);
  EXPECT_EQ(copy.FindId("bar", false), id_bar);

  table.Clear();
  EXPECT_EQ(table.Size(), 0);
  EXPECT_EQ(table.FindId("foo", false), Table::kNoId);
}

TEST(BiTableTest, CompactHashBiTableFlat) { TestCompactHashBiTable<HS_FLAT>(); }

TEST(BiTableTest, CompactHashBiTableStl) { TestCompactHashBiTable<HS_STL>(); }

struct IntFingerprint {
  ssize_t operator()(int x) const { return x; }
};

TEST(BiTableTest, VectorBiTableBasic) {
  VectorBiTable<int, int, IntFingerprint> table;
  EXPECT_EQ(table.Size(), 0);

  EXPECT_EQ(table.FindId(10, false), -1);

  const int id_10 = table.FindId(10, true);
  EXPECT_EQ(id_10, 0);
  EXPECT_EQ(table.Size(), 1);
  EXPECT_EQ(table.FindEntry(id_10), 10);

  const int id_5 = table.FindId(5, true);
  EXPECT_EQ(id_5, 1);
  EXPECT_EQ(table.Size(), 2);
  EXPECT_EQ(table.FindEntry(id_5), 5);

  EXPECT_EQ(table.FindId(10, false), id_10);
  EXPECT_EQ(table.FindId(10, true), id_10);
  EXPECT_EQ(table.Size(), 2);

  VectorBiTable<int, int, IntFingerprint> copy(table);
  EXPECT_EQ(copy.Size(), 2);
  EXPECT_EQ(copy.FindId(10, false), id_10);
  EXPECT_EQ(copy.FindEntry(id_5), 5);
}

struct SmallIntSelector {
  bool operator()(int x) const { return x >= 0 && x < 100; }
};

TEST(BiTableTest, VectorHashBiTableBasic) {
  using Table = VectorHashBiTable<int, int, SmallIntSelector, IntFingerprint>;
  Table table;
  EXPECT_EQ(table.Size(), 0);

  // 42 is routed to the vector storage path.
  EXPECT_EQ(table.FindId(42, false), Table::kNoId);
  const int id_42 = table.FindId(42, true);
  EXPECT_EQ(id_42, 0);
  EXPECT_EQ(table.FindEntry(id_42), 42);

  // 200 is routed to the compact hash storage path.
  EXPECT_EQ(table.FindId(200, false), Table::kNoId);
  const int id_200 = table.FindId(200, true);
  EXPECT_EQ(id_200, 1);
  EXPECT_EQ(table.FindEntry(id_200), 200);

  EXPECT_EQ(table.Size(), 2);
  EXPECT_EQ(table.FindId(42, false), id_42);
  EXPECT_EQ(table.FindId(200, false), id_200);

  Table copy(table);
  EXPECT_EQ(copy.Size(), 2);
  EXPECT_EQ(copy.FindId(42, false), id_42);
  EXPECT_EQ(copy.FindId(200, false), id_200);
}

TEST(BiTableTest, ErasableBiTableBasic) {
  ErasableBiTable<int, std::string, absl::Hash<std::string>> table;
  EXPECT_EQ(table.Size(), 0);

  EXPECT_EQ(table.FindId("foo", false), -1);

  const int id_foo = table.FindId("foo", true);
  EXPECT_EQ(id_foo, 0);
  EXPECT_EQ(table.Size(), 1);
  EXPECT_EQ(table.FindEntry(id_foo), "foo");

  const int id_bar = table.FindId("bar", true);
  EXPECT_EQ(id_bar, 1);
  EXPECT_EQ(table.Size(), 2);
  EXPECT_EQ(table.FindEntry(id_bar), "bar");

  // Erasing back element (id 1). Deque front is still "foo", so size remains 2
  // but "bar" lookup returns -1.
  table.Erase(1);
  EXPECT_EQ(table.Size(), 2);
  EXPECT_EQ(table.FindId("bar", false), -1);
  EXPECT_EQ(table.FindId("foo", false), 0);

  // Now erase front element (id 0). Both front entries are now empty, so deque
  // pops both and becomes empty.
  table.Erase(0);
  EXPECT_EQ(table.Size(), 0);
  EXPECT_EQ(table.FindId("foo", false), -1);
}

struct CountedEntry {
  int value = -1;
  int* copy_count = nullptr;

  CountedEntry() = default;
  CountedEntry(int v, int* count) : value(v), copy_count(count) {}
  CountedEntry(const CountedEntry& other)
      : value(other.value), copy_count(other.copy_count) {
    if (copy_count != nullptr) ++*copy_count;
  }
  // Only copy-construction is tracked.
  CountedEntry& operator=(const CountedEntry&) = default;

  bool operator==(const CountedEntry& other) const {
    return value == other.value;
  }
};

struct CountedEntryHash {
  size_t operator()(const CountedEntry& e) const {
    return absl::HashOf(e.value);
  }
};

TEST(BiTableTest, ErasableBiTableFindIdWithoutInsertDoesNotInsert) {
  ErasableBiTable<int, CountedEntry, CountedEntryHash> table;
  int copies = 0;

  // Looking up a missing entry with insert=false must not copy it into
  // entry2id_.
  EXPECT_EQ(table.FindId(CountedEntry(1, &copies), /*insert=*/false), -1);
  EXPECT_EQ(copies, 0);

  // Inserting copies into both entry2id_ and id2entry_, and a subsequent
  // non-inserting lookup finds it without making any more copies.
  EXPECT_EQ(table.FindId(CountedEntry(1, &copies), /*insert=*/true), 0);
  const int copies_after_insert = copies;
  EXPECT_GT(copies_after_insert, 0);
  EXPECT_EQ(table.FindId(CountedEntry(1, &copies), /*insert=*/false), 0);
  EXPECT_EQ(copies, copies_after_insert);
}

// The tables whose key sets hash through a pointer to the owning table are
// copyable but not assignable.
TEST(BiTableTest, SelfReferentialTablesAreNotAssignable) {
  using CompactTable = CompactHashBiTable<int, std::string>;
  EXPECT_FALSE(std::is_copy_assignable_v<CompactTable>);
  EXPECT_FALSE(std::is_move_assignable_v<CompactTable>);

  using VectorHashTable =
      VectorHashBiTable<int, int, SmallIntSelector, IntFingerprint>;
  EXPECT_FALSE(std::is_copy_assignable_v<VectorHashTable>);
  EXPECT_FALSE(std::is_move_assignable_v<VectorHashTable>);
}

struct AlwaysVectorSelector {
  template <typename T>
  bool operator()(const T&) const {
    return true;
  }
};

struct IdentitySsizeFingerprint {
  ssize_t operator()(ssize_t x) const { return x; }
};

struct IdentitySizeFingerprint {
  size_t operator()(size_t x) const { return x; }
};

TEST(BiTableTest, VectorBiTablesFindIdWithoutInsertDoesNotGrow) {
  // Huge valid fingerprints with insert=false must return -1 / kNoId without
  // resizing fp2id_ (which would fail allocation).
  VectorBiTable<int, ssize_t, IdentitySsizeFingerprint> vec_table;
  EXPECT_EQ(
      vec_table.FindId(std::numeric_limits<ssize_t>::max(), /*insert=*/false),
      -1);

  using HashVecTable = VectorHashBiTable<int, size_t, AlwaysVectorSelector,
                                         IdentitySizeFingerprint>;
  HashVecTable hash_vec_table;
  EXPECT_EQ(hash_vec_table.FindId(std::numeric_limits<size_t>::max() - 1,
                                  /*insert=*/false),
            HashVecTable::kNoId);
}

#if defined(GTEST_HAS_DEATH_TEST) &&                  \
    (!defined(NDEBUG) || ABSL_OPTION_HARDENED == 1 || \
     ABSL_OPTION_HARDENED == 2)
TEST(BiTableDeathTest, VectorBiTableRejectsNegativeFingerprint) {
  VectorBiTable<int, int, IntFingerprint> table;
  ASSERT_EQ(table.FindId(2, /*insert=*/true), 0);
  EXPECT_DEATH((void)table.FindId(-1, /*insert=*/false), "");
  EXPECT_DEATH((void)table.FindId(-1, /*insert=*/true), "");
  EXPECT_DEATH((void)table.FindId(-5, /*insert=*/true), "");
}

TEST(BiTableDeathTest, VectorHashBiTableRejectsInvalidFingerprint) {
  using SignedTable =
      VectorHashBiTable<int, int, AlwaysVectorSelector, IntFingerprint>;
  SignedTable signed_table;
  ASSERT_EQ(signed_table.FindId(2, /*insert=*/true), 0);
  EXPECT_DEATH((void)signed_table.FindId(-1, /*insert=*/false), "");
  EXPECT_DEATH((void)signed_table.FindId(-2, /*insert=*/true), "");

  using UnsignedTable = VectorHashBiTable<int, size_t, AlwaysVectorSelector,
                                          IdentitySizeFingerprint>;
  UnsignedTable unsigned_table;
  ASSERT_EQ(unsigned_table.FindId(2, /*insert=*/true), 0);
  EXPECT_DEATH((void)unsigned_table.FindId(std::numeric_limits<size_t>::max(),
                                           /*insert=*/false),
               "");
}
#endif

}  // namespace
}  // namespace fst
