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

#ifndef OPENFST_LIB_MAPPED_FILE_H_
#define OPENFST_LIB_MAPPED_FILE_H_

#include <algorithm>
#include <cstddef>
#include <istream>
#include <string>

#include "absl/base/attributes.h"
#include "absl/base/nullability.h"
#include "absl/types/span.h"
#ifdef _WIN32
#include <windows.h>
#endif

namespace fst {

// Describes a memory region owned by or borrowed through a `MappedFile`.
struct MemoryRegion {
  enum class Ownership {
    kBorrowed,
    kAllocated,
    kMapped,
  };

  void* data = nullptr;
  // Usable byte size starting at `data` (0 for `Borrow(void*)`).
  size_t size = 0;
  // Base address and total byte length of the OS mapping (`kMapped` only).
  void* mmap = nullptr;
  size_t mmap_size = 0;
  // Alignment passed to `operator new`/`delete` (`kAllocated` only).
  size_t align = 0;
  Ownership ownership = Ownership::kBorrowed;
#ifdef _WIN32
  HANDLE file_mapping = nullptr;
#endif
};

class MappedFile {
 public:
  ~MappedFile();

  void* mutable_data() const { return region_.data; }

  const void* data() const { return region_.data; }

  // Returns the usable byte size starting at `data()`. For regions created by
  // `Borrow(void*)`, the size is unknown and 0 is returned.
  size_t size() const { return region_.size; }

  // Returns a typed read-only view of the region. When non-empty, requires
  // `size()` to be a multiple of `sizeof(T)` and `data()` to be aligned to
  // `alignof(T)`.
  template <typename T>
  ABSL_ATTRIBUTE_ALWAYS_INLINE absl::Span<const T> AsSpan() const
      ABSL_ATTRIBUTE_LIFETIME_BOUND {
    const RawConstSpan s = CheckedSpan(sizeof(T), alignof(T));
    return absl::MakeConstSpan(static_cast<const T*>(s.data), s.count);
  }

  // Returns a typed writable view of an allocated region. Requires that the
  // region is not backed by a read-only file mapping, and when non-empty that
  // `size()` is a multiple of `sizeof(T)` and `data()` is aligned to
  // `alignof(T)`.
  template <typename T>
  ABSL_ATTRIBUTE_ALWAYS_INLINE absl::Span<T> AsMutableSpan()
      ABSL_ATTRIBUTE_LIFETIME_BOUND {
    const RawMutableSpan s = CheckedMutableSpan(sizeof(T), alignof(T));
    return absl::MakeSpan(static_cast<T*>(s.data), s.count);
  }

  // Returns a MappedFile object that contains the contents of the input stream
  // strm starting from the current file position with size bytes. The memorymap
  // bool is advisory, and Map will default to allocating and reading. The
  // source argument needs to contain the filename that was used to open the
  // input stream.
  static MappedFile* absl_nullable Map(std::istream& istrm, bool memorymap,
                                       const std::string& source, size_t size);

  // Returns a MappedFile object containing `count` elements of type `T` read
  // or memory-mapped from `istrm`. Returns nullptr if `count * sizeof(T)`
  // overflows `size_t` or if mapping/reading fails. Falls back to allocating
  // with `std::max(kArchAlignment, alignof(T))` when memory-mapping cannot
  // satisfy alignment or fails.
  template <typename T>
  ABSL_ATTRIBUTE_ALWAYS_INLINE static MappedFile* absl_nullable MapType(
      std::istream& istrm, bool memorymap, const std::string& source,
      size_t count) {
    return MapRegion(istrm, memorymap, source, count, sizeof(T),
                     std::max(kArchAlignment, alignof(T)));
  }

  // Returns a MappedFile object that contains the contents of the file referred
  // to by the file descriptor starting from pos with size bytes. If the
  // memory mapping fails (including if `fd` is not a regular file or
  // `pos + size` exceeds the file size at mapping time), nullptr is returned.
  // Concurrent truncation of a mapped file by another writer can still raise
  // SIGBUS on access. In contrast to Map(), this factory function does not
  // backoff to allocating and reading.
  static MappedFile* absl_nullable MapFromFileDescriptor(int fd, size_t pos,
                                                         size_t size);

  // Creates a MappedFile object with a new'ed block of memory of size. The
  // align argument can be used to specify a desired block alignment.
  // This is RECOMMENDED FOR INTERNAL USE ONLY as it may change in future
  // releases.
  static MappedFile* Allocate(size_t size, size_t align = kArchAlignment);

  // Creates a MappedFile object with a new'ed block of memory with enough
  // space for count elements of type T, correctly aligned for the type.
  // Requires `count <= std::numeric_limits<size_t>::max() / sizeof(T)`.
  // This is RECOMMENDED FOR INTERNAL USE ONLY as it may change in future
  // releases.
  template <typename T>
  ABSL_ATTRIBUTE_ALWAYS_INLINE static MappedFile* AllocateType(size_t count) {
    return AllocateElements(count, sizeof(T), alignof(T));
  }

  // Creates a MappedFile object pointing to a borrowed reference to data. This
  // block of memory is not owned by the MappedFile object and will not be
  // freed. This is RECOMMENDED FOR INTERNAL USE ONLY, may change in future
  // releases.
  static MappedFile* Borrow(void* data);

  // Alignment required for mapping structures in bytes. Regions of memory that
  // are not aligned upon a 128-bit boundary are read from the file instead.
  // This is consistent with the alignment boundary set in ConstFst and
  // CompactFst.
  static constexpr size_t kArchAlignment = 16;

  static constexpr size_t kMaxReadChunk = 256 * 1024 * 1024;  // 256 MB.

 private:
  struct RawConstSpan {
    const void* data;
    size_t count;
  };
  struct RawMutableSpan {
    void* data;
    size_t count;
  };

  explicit MappedFile(const MemoryRegion& region);

  static MappedFile* absl_nullable MapRegion(std::istream& istrm,
                                             bool memorymap,
                                             const std::string& source,
                                             size_t count, size_t elem_size,
                                             size_t align);

  bool is_mmap() const {
    return region_.ownership == MemoryRegion::Ownership::kMapped;
  }

  // Out-of-line validation helpers shared by all `AsSpan<T>()`,
  // `AsMutableSpan<T>()`, and `AllocateType<T>()` instantiations to avoid
  // duplicating hardening checks in every translation unit.
  RawConstSpan CheckedSpan(size_t elem_size, size_t align) const;
  RawMutableSpan CheckedMutableSpan(size_t elem_size, size_t align);
  static MappedFile* AllocateElements(size_t count, size_t elem_size,
                                      size_t align);

  MemoryRegion region_;
  MappedFile(const MappedFile&) = delete;
  MappedFile& operator=(const MappedFile&) = delete;
};
}  // namespace fst

#endif  // OPENFST_LIB_MAPPED_FILE_H_
