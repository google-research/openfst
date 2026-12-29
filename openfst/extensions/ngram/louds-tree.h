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

#ifndef OPENFST_EXTENSIONS_NGRAM_LOUDS_TREE_H_
#define OPENFST_EXTENSIONS_NGRAM_LOUDS_TREE_H_

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <ios>
#include <istream>
#include <limits>
#include <memory>
#include <ostream>
#include <utility>
#include <vector>

#include "absl/types/span.h"
#include "openfst/extensions/ngram/bitmap-index.h"

namespace fst {

// This is an implementation of the LOUDS tree data structure
// built on the BitmapIndex bitstring class.
// See: Engineering the LOUDS Succinct Tree Representation
// Init(degreesequence) must be called to verify the tree structure
// and initialize the tree.
class LoudsTree {
 public:
  LoudsTree() : initialized_(false) {}

  LoudsTree(const LoudsTree& other)
      : bm_(other.bm_), initialized_(other.initialized_) {
    if (other.initialized_) {
      bitmap_.BuildIndex(bm_, other.bitmap_.Bits());
    }
  }

  LoudsTree(LoudsTree&&) = default;

  // Initializes the LOUDS tree from a degree sequence. The degree sequence
  // must encode a valid tree in BFS order.
  // The degree sequence is the number of children per node. So, the tree
  //                     ●
  //                    ╱ ╲
  //                   ●   ●
  //                      ╱ ╲
  //                     ●   ●
  // would have degree sequence {2, 0, 2, 0, 0}
  // Returns true if the initialization is successful.
  bool Init(absl::Span<const size_t> degreeseq) {
    const size_t nodes = degreeseq.size();
    // BitmapIndex requires num_bits = 2 * nodes + 1 < 2^32.
    if (static_cast<uint64_t>(nodes) > kMaxNodes) {
      initialized_ = false;
      return false;
    }
    if (nodes > 0) {
      // A BFS degree sequence encodes a valid tree iff every visited node has
      // an available parent slot (starting with 1 slot for the root) and the
      // total number of edges equals `nodes - 1`.
      size_t degsum = 0;
      size_t open_slots = 1;
      for (size_t i = 0; i < nodes; ++i) {
        if (open_slots == 0 || degreeseq[i] > nodes - 1 - degsum) {
          initialized_ = false;
          return false;
        }
        --open_slots;
        degsum += degreeseq[i];
        open_slots += degreeseq[i];
      }
      if (degsum != nodes - 1) {
        initialized_ = false;
        return false;
      }
    }

    const size_t num_bits = 2 * nodes + 1;
    const size_t storage_size = BitmapIndex::StorageSize(num_bits);
    std::vector<uint64_t> bm(storage_size, 0);
    if (nodes > 0) {
      size_t cur = 2;
      BitmapIndex::Set(absl::MakeSpan(bm), 0);
      for (const size_t deg : degreeseq) {
        for (size_t i = 0; i < deg; ++i) {
          BitmapIndex::Set(absl::MakeSpan(bm), cur++);
        }
        ++cur;
      }
    }
    bm_ = std::move(bm);
    bitmap_.BuildIndex(bm_, num_bits);
    initialized_ = true;
    return true;
  }

  size_t NumNodes() const {
    // If nodes > 0, then bits = 2 * nodes + 1, so nodes = (bits - 1) / 2. The
    // number of bits is always odd, so using bits / 2 gives the same answer
    // for bits > 0, and also handles bits == 0.
    return bitmap_.Bits() / 2;
  }

  size_t NumEdges() const {
    const size_t num_nodes = NumNodes();
    return num_nodes == 0 ? 0 : num_nodes - 1;
  }

  // REQUIRES: 0 <= node < NumStates().
  bool IsLeaf(size_t node) const {
    const auto selects = bitmap_.Select0s(node);
    const auto s0n = selects.first;
    const auto s0n1 = selects.second;
    return bitmap_.Rank1(s0n) == bitmap_.Rank1(s0n1);
  }

  // REQUIRES: 0 <= node < NumStates().
  size_t FirstChild(size_t node) const {
    const auto selects = bitmap_.Select0s(node);
    const auto s0n = selects.first;
    const auto s0n1 = selects.second;
    const auto first = bitmap_.Rank1(s0n1);
    const auto last = bitmap_.Rank1(s0n);
    return first == last ? std::numeric_limits<size_t>::max()
                         : bitmap_.Rank1(s0n + 1);
  }

  // REQUIRES: 0 <= node < NumStates().
  size_t LastChild(size_t node) const {
    const auto selects = bitmap_.Select0s(node);
    const auto s0n = selects.first;
    const auto s0n1 = selects.second;
    const auto first = bitmap_.Rank1(s0n1);
    const auto last = bitmap_.Rank1(s0n);
    return first == last ? std::numeric_limits<size_t>::max()
                         : bitmap_.Rank1(s0n1 - 1);
  }

  // Returns a pair containing the first and last child of a node or
  // (size_t max(), size_t max()) if it is a leaf.
  // REQUIRES: 0 <= node < NumStates().
  std::pair<size_t, size_t> FirstAndLastChild(size_t node) const {
    const auto selects = bitmap_.Select0s(node);
    const auto s0n = selects.first;
    const auto s0n1 = selects.second;
    const auto first = bitmap_.Rank1(s0n1);
    const auto last = bitmap_.Rank1(s0n);
    return first == last ? std::make_pair(std::numeric_limits<size_t>::max(),
                                          std::numeric_limits<size_t>::max())
                         : std::make_pair(bitmap_.Rank1(s0n + 1),
                                          bitmap_.Rank1(s0n1 - 1));
  }

  // REQUIRES: 0 <= node < NumStates().
  size_t NumChildren(size_t node) const {
    const auto firstlast = FirstAndLastChild(node);
    return firstlast.first == std::numeric_limits<size_t>::max()
               ? 0
               : firstlast.second - firstlast.first + 1;
  }

  // Returns true if node is a child of parent.
  // REQUIRES: 0 <= node < NumStates().
  bool IsChild(size_t parent, size_t node) const {
    if (node <= parent) {
      return false;
    }
    const auto firstlast = FirstAndLastChild(parent);
    const auto first = firstlast.first;
    const auto last = firstlast.second;
    return (first != std::numeric_limits<size_t>::max()) &&
           (first <= node && node <= last);
  }

  // Returns the parent of a given node or size_t max() if it is the root.
  // REQUIRES: 0 <= node < NumStates()
  size_t Parent(size_t node) const {
    return node == 0 ? std::numeric_limits<size_t>::max()
                     : bitmap_.Rank0(bitmap_.Select1(node)) - 1;
  }

  // Returns the Nth child of a node or size_t max() if it has fewer than n
  // children. REQUIRES: 0 <= node < NumStates().
  size_t NthChild(size_t node, size_t n) const {
    const auto firstlast = FirstAndLastChild(node);
    if (firstlast.first == std::numeric_limits<size_t>::max()) {
      return std::numeric_limits<size_t>::max();
    }
    return firstlast.first + n - 1 <= firstlast.second
               ? firstlast.first + n - 1
               : std::numeric_limits<size_t>::max();
  }

  // Returns true if the tree is properly initialized..
  bool IsInitialized() const { return initialized_; }

  bool Write(std::ostream& strm) const {
    if (!initialized_ || bm_.empty()) return false;
    const uint64_t nodes = NumNodes();
    strm.write(reinterpret_cast<const char*>(&nodes), sizeof(nodes));
    strm.write(reinterpret_cast<const char*>(bm_.data()),
               static_cast<std::streamsize>(
                   sizeof(bm_[0]) * BitmapIndex::StorageSize(
                                        static_cast<size_t>(nodes * 2 + 1))));
    return static_cast<bool>(strm);
  }

  // Reads a serialized LoudsTree from `strm`. On I/O or validation failure,
  // marks `strm` failed (`std::ios::failbit`) and returns nullptr so callers
  // checking `!strm` detect malformed data as well as short reads.
  static std::shared_ptr<LoudsTree> Read(std::istream& strm) {
    uint64_t nodes = 0;
    strm.read(reinterpret_cast<char*>(&nodes), sizeof(nodes));
    if (!strm) return nullptr;
    if (nodes > kMaxNodes) {
      // Mark stream failed to match the I/O-failure path for `!strm` callers.
      strm.setstate(std::ios::failbit);
      return nullptr;
    }
    const size_t num_bits = static_cast<size_t>(nodes * 2 + 1);
    const size_t storage_size = BitmapIndex::StorageSize(num_bits);
    // Read in bounded chunks so a short/truncated stream with a large `nodes`
    // header cannot trigger an upfront multi-hundred-MiB allocation.
    constexpr size_t kReadChunkWords = size_t{1} << 16;  // 512 KiB
    std::vector<uint64_t> bm;
    size_t words_read = 0;
    while (words_read < storage_size) {
      const size_t chunk = std::min(kReadChunkWords, storage_size - words_read);
      bm.resize(words_read + chunk);
      strm.read(reinterpret_cast<char*>(bm.data() + words_read),
                static_cast<std::streamsize>(sizeof(bm[0]) * chunk));
      if (!strm) return nullptr;
      words_read += chunk;
    }
    const size_t rem = num_bits % BitmapIndex::kStorageBitSize;
    if ((rem != 0 && (bm.back() >> rem) != 0) ||
        !IsValidLoudsBitmap(bm, static_cast<size_t>(nodes))) {
      // Mark stream failed to match the I/O-failure path for `!strm` callers.
      strm.setstate(std::ios::failbit);
      return nullptr;
    }
    auto lt = std::make_shared<LoudsTree>();
    lt->Init(std::move(bm), static_cast<size_t>(nodes));
    return lt;
  }

 private:
  // Maximum supported node count so `2 * nodes + 1 <= 2^32 - 513`, keeping
  // `num_bits_ + kBitsPerRankIndexEntry - 1` within 32-bit `size_t` in
  // `BitmapIndex::FindInvertedRankIndexEntry` (kBitsPerRankIndexEntry == 512).
  static constexpr uint64_t kMaxNodes = (uint64_t{1} << 31) - 257;

  // Verifies that `bm` (whose padding bits beyond `2 * nodes + 1` are already
  // known to be zero) encodes a valid LOUDS tree matching `Init(degreeseq)`.
  static bool IsValidLoudsBitmap(absl::Span<const uint64_t> bm, size_t nodes) {
    if (nodes == 0) {
      return !bm.empty() && bm[0] == 0;
    }
    if (!BitmapIndex::Get(bm, 0) || BitmapIndex::Get(bm, 1)) return false;
    // After the super-root prefix `10`, `ones = 1` (the root node) and
    // `zeros = 1`. Every 1-bit in `[2, 2 * nodes - 1]` adds a child node and
    // every 0-bit terminates a node's child list; `zeros <= ones` holds at
    // every prefix iff no node is visited without an available parent slot.
    size_t ones = 1;
    size_t zeros = 1;
    for (size_t idx = 2; idx < 2 * nodes; ++idx) {
      if (BitmapIndex::Get(bm, idx)) {
        if (++ones > nodes) return false;
      } else {
        if (++zeros > ones) return false;
      }
    }
    return ones == nodes && !BitmapIndex::Get(bm, 2 * nodes);
  }

  // Initialize given the bit representation of the tree, used only for
  // read/write.
  bool Init(std::vector<uint64_t> bm, size_t nodes) {
    const size_t num_bits = 2 * nodes + 1;
    bm_ = std::move(bm);
    bitmap_.BuildIndex(bm_, num_bits);
    initialized_ = true;
    return true;
  }

  BitmapIndex bitmap_;
  std::vector<uint64_t> bm_;
  bool initialized_;
};

}  // namespace fst

#endif  // OPENFST_EXTENSIONS_NGRAM_LOUDS_TREE_H_
