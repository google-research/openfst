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

#include "openfst/lib/mapped-file.h"

#include <fcntl.h>

#include <cstddef>
#include <cstdint>
#include <limits>
#include <new>

#include "absl/base/macros.h"
#include "absl/base/nullability.h"
#include "absl/types/span.h"

#ifdef _WIN32
#include <io.h>         // for _get_osfhandle, _open
#include <memoryapi.h>  // for CreateFileMapping, UnmapViewOfFile
#include <windows.h>
#else
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#endif  // _WIN32

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <ios>
#include <istream>
#include <memory>
#include <string>

#include "absl/log/log.h"

namespace fst {

namespace {
#ifdef _WIN32
constexpr DWORD DWORD_MAX = std::numeric_limits<DWORD>::max();
#endif  // _WIN32

// Validates `fd` and maps `[pos, pos + size)` into `*region`. Sets
// `*out_of_range` to true (when non-null) if `fd` is a valid regular file whose
// size is smaller than `pos + size`.
bool MapFdIntoRegion(int fd, size_t pos, size_t size, MemoryRegion* region,
                     bool* absl_nullable out_of_range) {
#ifdef _WIN32
  SYSTEM_INFO sysInfo;
  GetSystemInfo(&sysInfo);
  const DWORD pagesize = sysInfo.dwAllocationGranularity;
#else
  const int64_t pagesize = sysconf(_SC_PAGESIZE);
#endif  // _WIN32
  if (pagesize <= 0) {
    LOG(ERROR) << "MapFromFileDescriptor: Invalid page size " << pagesize;
    return false;
  }

  const size_t page_size = static_cast<size_t>(pagesize);
  const size_t offset = pos % page_size;
  const size_t offset_pos = pos - offset;
  if (size > std::numeric_limits<size_t>::max() - offset) {
    LOG(ERROR) << "MapFromFileDescriptor: Integer overflow computing "
                  "mapping size for fd="
               << fd << " size=" << size << " offset=" << offset;
    return false;
  }
  const size_t upsize = size + offset;

#ifdef _WIN32
  if (fd == -1) {
    LOG(ERROR) << "Invalid file descriptor fd=" << fd;
    return false;
  }
  HANDLE file = reinterpret_cast<HANDLE>(_get_osfhandle(fd));
  if (file == INVALID_HANDLE_VALUE) {
    LOG(ERROR) << "Invalid file descriptor fd=" << fd;
    return false;
  }
  if (GetFileType(file) != FILE_TYPE_DISK) {
    LOG(ERROR) << "MapFromFileDescriptor: Non-regular file for fd=" << fd;
    return false;
  }
  LARGE_INTEGER file_size_li;
  if (!GetFileSizeEx(file, &file_size_li)) {
    LOG(ERROR) << "MapFromFileDescriptor: Failed to get file size for fd=" << fd
               << ": " << GetLastError();
    return false;
  }
  if (file_size_li.QuadPart < 0) {
    LOG(ERROR) << "MapFromFileDescriptor: Invalid negative file size "
               << file_size_li.QuadPart << " for fd=" << fd;
    return false;
  }
  const uint64_t file_size = static_cast<uint64_t>(file_size_li.QuadPart);
  if (static_cast<uint64_t>(pos) > file_size ||
      static_cast<uint64_t>(size) > file_size - static_cast<uint64_t>(pos)) {
    if (out_of_range != nullptr) *out_of_range = true;
    LOG(ERROR) << "MapFromFileDescriptor: Requested range [" << pos << ", "
               << pos << " + " << size << ") exceeds file size " << file_size
               << " for fd=" << fd;
    return false;
  }
  const DWORD max_size_hi =
      sizeof(size_t) > sizeof(DWORD) ? upsize >> (CHAR_BIT * sizeof(DWORD)) : 0;
  const DWORD max_size_lo = upsize & DWORD_MAX;
  HANDLE file_mapping = CreateFileMappingA(file, nullptr, PAGE_READONLY,
                                           max_size_hi, max_size_lo, nullptr);
  if (file_mapping == INVALID_HANDLE_VALUE) {
    LOG(ERROR) << "Can't create mapping for fd=" << fd << " size=" << upsize
               << ": " << GetLastError();
    return false;
  }

  const DWORD offset_pos_hi = sizeof(size_t) > sizeof(DWORD)
                                  ? offset_pos >> (CHAR_BIT * sizeof(DWORD))
                                  : 0;
  const DWORD offset_pos_lo = offset_pos & DWORD_MAX;
  void* map = MapViewOfFile(file_mapping, FILE_MAP_READ, offset_pos_hi,
                            offset_pos_lo, upsize);
  if (!map) {
    LOG(ERROR) << "mmap failed for fd=" << fd << " size=" << upsize
               << " offset=" << offset_pos << ": " << GetLastError();
    CloseHandle(file_mapping);
    return false;
  }
#else
  struct stat st;
  if (fstat(fd, &st) != 0) {
    LOG(ERROR) << "MapFromFileDescriptor: fstat failed for fd=" << fd << ": "
               << strerror(errno);
    return false;
  }
  if (!S_ISREG(st.st_mode) || st.st_size < 0) {
    LOG(ERROR) << "MapFromFileDescriptor: Non-regular file or invalid size "
                  "for fd="
               << fd;
    return false;
  }
  const uint64_t file_size = static_cast<uint64_t>(st.st_size);
  if (static_cast<uint64_t>(pos) > file_size ||
      static_cast<uint64_t>(size) > file_size - static_cast<uint64_t>(pos)) {
    if (out_of_range != nullptr) *out_of_range = true;
    LOG(ERROR) << "MapFromFileDescriptor: Requested range [" << pos << ", "
               << pos << " + " << size << ") exceeds file size " << file_size
               << " for fd=" << fd;
    return false;
  }
  void* map = mmap(nullptr, upsize, PROT_READ, MAP_SHARED, fd, offset_pos);
  if (map == MAP_FAILED) {
    LOG(ERROR) << "mmap failed for fd=" << fd << " size=" << upsize
               << " offset=" << offset_pos;
    return false;
  }
#endif
  *region = MemoryRegion{};
  region->data = static_cast<void*>(static_cast<char*>(map) + offset);
  region->size = size;
  region->mmap = map;
  region->mmap_size = upsize;
  region->ownership = MemoryRegion::Ownership::kMapped;
#ifdef _WIN32
  region->file_mapping = file_mapping;
#endif  // _WIN32
  return true;
}

}  // namespace

MappedFile::MappedFile(const MemoryRegion& region) : region_(region) {}

MappedFile::~MappedFile() {
  switch (region_.ownership) {
    case MemoryRegion::Ownership::kMapped:
      VLOG(2) << "munmap'ed " << region_.mmap_size << " bytes at "
              << region_.mmap;
#ifdef _WIN32
      if (UnmapViewOfFile(region_.mmap) != 0) {
        LOG(ERROR) << "Failed to unmap region: " << GetLastError();
      }
      CloseHandle(region_.file_mapping);
#else
      if (munmap(region_.mmap, region_.mmap_size) != 0) {
        LOG(ERROR) << "Failed to unmap region: " << strerror(errno);
      }
#endif
      break;
    case MemoryRegion::Ownership::kAllocated:
      if (region_.data != nullptr) {
        operator delete(region_.data, region_.size,
                        std::align_val_t{region_.align});
      }
      break;
    case MemoryRegion::Ownership::kBorrowed:
      break;
  }
}

MappedFile* absl_nullable MappedFile::Map(std::istream& istrm, bool memorymap,
                                          const std::string& source,
                                          size_t size) {
  return MapRegion(istrm, memorymap, source, size, /*elem_size=*/1,
                   kArchAlignment);
}

MappedFile* absl_nullable MappedFile::MapRegion(std::istream& istrm,
                                                bool memorymap,
                                                const std::string& source,
                                                size_t count, size_t elem_size,
                                                size_t align) {
  if (elem_size == 0 ||
      count > std::numeric_limits<size_t>::max() / elem_size) {
    LOG(ERROR) << "MappedFile::Map: Byte size overflow for " << count
               << " elements of size " << elem_size << " in \"" << source
               << "\"";
    return nullptr;
  }
  const size_t size = count * elem_size;
  const auto spos = istrm.tellg();
  VLOG(2) << "memorymap: " << (memorymap ? "true" : "false") << " source: \""
          << source << "\""
          << " size: " << size << " offset: " << spos;
  if (size == 0) {
    return Allocate(0, align);
  }
  // Bound `spos` to the range representable in both `size_t` and
  // `std::streamoff` before casting, so offsets >= 4 GiB are not silently
  // truncated on ILP32 platforms where `sizeof(size_t) <
  // sizeof(std::streamoff)`.
  auto fits_offset = [size](std::streamoff off) {
    if (off < 0) return false;
    if constexpr (sizeof(size_t) < sizeof(std::streamoff)) {
      constexpr auto kMaxSizeT =
          static_cast<std::streamoff>(std::numeric_limits<size_t>::max());
      return off <= kMaxSizeT && static_cast<size_t>(off) <=
                                     std::numeric_limits<size_t>::max() - size;
    } else {
      constexpr auto kMaxStreamOff =
          static_cast<size_t>(std::numeric_limits<std::streamoff>::max());
      return size <= kMaxStreamOff &&
             static_cast<size_t>(off) <= kMaxStreamOff - size;
    }
  };
  const std::streamoff off = spos;
  if (memorymap && fits_offset(off) && static_cast<size_t>(off) % align == 0) {
    const size_t pos = static_cast<size_t>(off);
#ifdef _WIN32
    const int fd = _open(source.c_str(), _O_RDONLY);
#else
    const int fd = open(source.c_str(), O_RDONLY);
#endif
    if (fd != -1) {
      bool out_of_range = false;
      MemoryRegion region;
      const bool mapped =
          MapFdIntoRegion(fd, pos, size, &region, &out_of_range);
      const int close_ret = close(fd);
      const int close_errno = errno;
      std::unique_ptr<MappedFile> mmf =
          mapped ? std::unique_ptr<MappedFile>(new MappedFile(region))
                 : nullptr;
      if (close_ret == 0 && mmf != nullptr) {
        if (reinterpret_cast<uintptr_t>(mmf->data()) % align == 0) {
          istrm.seekg(static_cast<std::streamoff>(pos + size), std::ios::beg);
          if (istrm) {
            VLOG(2) << "mmap'ed region of " << size << " at offset " << pos
                    << " from " << source << " to addr " << mmf->region_.mmap;
            return mmf.release();
          }
        }
      } else {
        if (close_ret != 0) {
          LOG(WARNING) << "Closing mapped file descriptor failed: "
                       << strerror(close_errno);
        }
        if (mmf == nullptr) {
          LOG(WARNING) << "Mapping of file \"" << source << "\" failed";
          // Avoid falling through to Allocate(size, align) when the backing
          // regular file is already known to be shorter than `pos + size`.
          if (out_of_range) return nullptr;
        }
      }
    }
  }

  // If all else fails, reads from the file into the allocated buffer.
  if (memorymap) {
    LOG(INFO) << "File mapping at offset " << spos << " of file " << source
              << " could not be honored, reading instead";
  }
  // Reads the file into the buffer in chunks not larger than kMaxReadChunk.
  std::unique_ptr<MappedFile> mf(Allocate(size, align));
  absl::Span<char> remaining = mf->AsMutableSpan<char>();
  while (!remaining.empty()) {
    const size_t next_size = std::min(remaining.size(), kMaxReadChunk);
    const auto current_pos = istrm.tellg();
    if (!istrm.read(remaining.data(), next_size)) {
      LOG(ERROR) << "Failed to read " << next_size << " bytes at offset "
                 << current_pos << "from \"" << source << "\"";
      return nullptr;
    }
    remaining.remove_prefix(next_size);
    VLOG(2) << "Read " << next_size << " bytes. " << remaining.size()
            << " remaining";
  }
  return mf.release();
}

MappedFile* absl_nullable MappedFile::MapFromFileDescriptor(int fd, size_t pos,
                                                            size_t size) {
  MemoryRegion region;
  if (!MapFdIntoRegion(fd, pos, size, &region, /*out_of_range=*/nullptr)) {
    return nullptr;
  }
  return new MappedFile(region);
}

MappedFile::RawConstSpan MappedFile::CheckedSpan(size_t elem_size,
                                                 size_t align) const {
  const size_t n = size();
  if (n == 0) return {nullptr, 0};
  ABSL_HARDENING_ASSERT(elem_size > 0 && n % elem_size == 0);
  ABSL_HARDENING_ASSERT(align > 0 &&
                        reinterpret_cast<uintptr_t>(region_.data) % align == 0);
  return {region_.data, n / elem_size};
}

MappedFile::RawMutableSpan MappedFile::CheckedMutableSpan(size_t elem_size,
                                                          size_t align) {
  ABSL_HARDENING_ASSERT(!is_mmap());
  const RawConstSpan s = CheckedSpan(elem_size, align);
  return {const_cast<void*>(s.data), s.count};
}

MappedFile* MappedFile::AllocateElements(size_t count, size_t elem_size,
                                         size_t align) {
  ABSL_HARDENING_ASSERT(
      elem_size > 0 && count <= std::numeric_limits<size_t>::max() / elem_size);
  return Allocate(count * elem_size, align);
}

MappedFile* MappedFile::Allocate(size_t size, size_t align) {
  ABSL_HARDENING_ASSERT(size == 0 || (align > 0 && (align & (align - 1)) == 0));
  MemoryRegion region;
  region.size = size;
  region.ownership = MemoryRegion::Ownership::kAllocated;
  if (size > 0) {
    region.align = align;
    region.data = static_cast<char*>(operator new(size, std::align_val_t{align}
                                                  ));
  }
  return new MappedFile(region);
}

MappedFile* MappedFile::Borrow(void* data) {
  MemoryRegion region;
  region.data = data;
  region.ownership = MemoryRegion::Ownership::kBorrowed;
  return new MappedFile(region);
}

}  // namespace fst
