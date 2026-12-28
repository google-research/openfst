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

#include <cstddef>
#include <cstdint>
#include <istream>
#include <limits>
#include <string>

#include "absl/base/attributes.h"
#include "absl/base/macros.h"
#include "absl/base/nullability.h"
#include "absl/types/span.h"
#ifdef _WIN32
#include <windows.h>
#endif

namespace fst {

// A memory region is a simple abstraction for allocated memory or data from
// memory-mapped files. If mmap is null, then data represents an owned region
// of size bytes. Otherwise, mmap and size refer to the mapping and data is a
// casted pointer to a region contained within [mmap, mmap + size). If size is
// 0, then mmap and data refer to a block of memory managed externally by some
// other allocator. The offset is used when allocating memory to providing
// padding for alignment.
struct MemoryRegion {
  void* data;
  void* mmap;
  size_t size;
  size_t offset;
#ifdef _WIN32
  HANDLE file_mapping;
#endif
};

class MappedFile {
 public:
  ~MappedFile();

  void* mutable_data() const { return region_.data; }

  const void* data() const { return region_.data; }

  // Returns the usable byte size starting at `data()`. For regions created by
  // `Borrow(void*)`, the size is unknown and 0 is returned.
  size_t size() const {
    return region_.mmap != nullptr ? region_.size - region_.offset
                                   : region_.size;
  }

  // Returns a read-only view of the region's usable bytes. Empty for regions
  // created by `Borrow(void*)`.
  absl::Span<const std::byte> bytes() const ABSL_ATTRIBUTE_LIFETIME_BOUND {
    return absl::MakeConstSpan(static_cast<const std::byte*>(region_.data),
                               size());
  }

  // Returns a writable view of an allocated region's usable bytes. Requires
  // that the region is not backed by a read-only file mapping.
  absl::Span<std::byte> mutable_bytes() ABSL_ATTRIBUTE_LIFETIME_BOUND {
    ABSL_HARDENING_ASSERT(region_.mmap == nullptr || region_.size == 0);
    return absl::MakeSpan(static_cast<std::byte*>(region_.data), size());
  }

  // Returns a typed read-only view of the region. When non-empty, requires
  // `size()` to be a multiple of `sizeof(T)` and `data()` to be aligned to
  // `alignof(T)`.
  template <typename T>
  absl::Span<const T> AsSpan() const ABSL_ATTRIBUTE_LIFETIME_BOUND {
    const size_t n = size();
    if (n == 0) return {};
    ABSL_HARDENING_ASSERT(n % sizeof(T) == 0);
    ABSL_HARDENING_ASSERT(
        reinterpret_cast<uintptr_t>(region_.data) % alignof(T) == 0);
    return absl::MakeConstSpan(static_cast<const T*>(region_.data),
                               n / sizeof(T));
  }

  // Returns a typed writable view of an allocated region. Requires that the
  // region is not backed by a read-only file mapping, and when non-empty that
  // `size()` is a multiple of `sizeof(T)` and `data()` is aligned to
  // `alignof(T)`.
  template <typename T>
  absl::Span<T> AsMutableSpan() ABSL_ATTRIBUTE_LIFETIME_BOUND {
    ABSL_HARDENING_ASSERT(region_.mmap == nullptr || region_.size == 0);
    const size_t n = size();
    if (n == 0) return {};
    ABSL_HARDENING_ASSERT(n % sizeof(T) == 0);
    ABSL_HARDENING_ASSERT(
        reinterpret_cast<uintptr_t>(region_.data) % alignof(T) == 0);
    return absl::MakeSpan(static_cast<T*>(region_.data), n / sizeof(T));
  }

  // Returns a MappedFile object that contains the contents of the input stream
  // strm starting from the current file position with size bytes. The memorymap
  // bool is advisory, and Map will default to allocating and reading. The
  // source argument needs to contain the filename that was used to open the
  // input stream.
  static MappedFile* absl_nullable Map(std::istream& istrm, bool memorymap,
                                       const std::string& source, size_t size);

  // Returns a MappedFile object that contains the contents of the file referred
  // to by the file descriptor starting from pos with size bytes. If the
  // memory mapping fails, nullptr is returned. In contrast to Map(), this
  // factory function does not backoff to allocating and reading.
  static MappedFile* absl_nullable MapFromFileDescriptor(int fd, size_t pos,
                                                         size_t size);

  // Creates a MappedFile object with a new'ed block of memory of size. The
  // align argument can be used to specify a desired block alignment.
  // This is RECOMMENDED FOR INTERNAL USE ONLY as it may change in future
  // releases.
  static MappedFile* Allocate(size_t size, size_t align = kArchAlignment);

  // Creates a MappedFile object with a new'ed block of memory with enough
  // space for count elements of type T, correctly aligned for the type.
  // This is RECOMMENDED FOR INTERNAL USE ONLY as it may change in future
  // releases.
  template <typename T>
  static MappedFile* AllocateType(size_t count) {
    ABSL_HARDENING_ASSERT(count <=
                          std::numeric_limits<size_t>::max() / sizeof(T));
    return Allocate(sizeof(T) * count, alignof(T));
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
  explicit MappedFile(const MemoryRegion& region);

  MemoryRegion region_;
  MappedFile(const MappedFile&) = delete;
  MappedFile& operator=(const MappedFile&) = delete;
};
}  // namespace fst

#endif  // OPENFST_LIB_MAPPED_FILE_H_
