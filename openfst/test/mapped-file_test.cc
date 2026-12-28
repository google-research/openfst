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

#include "openfst/lib/mapped-file.h"

#include <errno.h>
#include <fcntl.h>
#ifndef _WIN32
#include <unistd.h>
#endif  // _WIN32

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <memory>
#include <sstream>
#include <string>

#include "gtest/gtest.h"
#include "absl/base/options.h"
#include "absl/log/check.h"
#include "absl/memory/memory.h"
#include "absl/types/span.h"
#include "openfst/lib/file-util.h"

#if defined(_WIN32)
#include "absl/strings/str_cat.h"
#include "absl/strings/string_view.h"
#endif  // _WIN32
#if !defined(_WIN32) && !defined(O_TMPFILE)
#include "openfst/compat/file_path.h"
#endif  // _WIN32 || O_TMPFILE

#if defined(_WIN32) && !defined(PATH_MAX)
#define PATH_MAX MAX_PATH
#endif  // _WIN32 && !PATH_MAX

namespace fst {
namespace {
// Calls ::close on fd on destruction.
struct ScopedFd {
  explicit ScopedFd(int fd) : fd(fd) {}
  ~ScopedFd() { ::close(fd); }
  const int fd;
};

ScopedFd OpenReadOnly(const std::string& filename) {
#ifdef _WIN32
  return ScopedFd(::_open(filename.c_str(), _O_RDONLY));
#else
  return ScopedFd(::open(filename.c_str(), O_RDONLY));
#endif  // _WIN32
}

// TODO: We can make this implementatio cleaner.
ScopedFd OpenWriteOnlyTemp() {
#ifdef _WIN32
  char buffer[PATH_MAX + 1];
  const DWORD ret = GetTempPathA(ARRAYSIZE(buffer), buffer);
  EXPECT_NE(0, ret) << "Unable to get temporary path: " << GetLastError();
  if (ret == 0) {
    return ScopedFd(-1);
  }
  const int fd =
      ::_open(absl::StrCat(absl::string_view(buffer, ret), "/tmpfile").c_str(),
              _O_WRONLY | _O_CREAT | _O_TEMPORARY, _S_IREAD | _S_IWRITE);
#elif defined(O_TMPFILE)
  // Linux platforms only.
  // See https://man7.org/linux/man-pages/man2/open.2.html.
  const int fd =
      ::open(::testing::TempDir().c_str(), O_WRONLY | O_TMPFILE, 644);
#else
  std::string path_template =
      JoinPath(::testing::TempDir(), "mapped-XXXXXX");
  // Not part of std:: namespace.
  const int fd = mkstemp(path_template.data());
#endif  // _WIN32
  return ScopedFd(fd);
}

class MappedFileTest : public testing::Test {
 protected:
  void SetUp() override {
    filename_ = "openfst/test/testdata/mapped-file/heart.txt";
  }
  std::string filename_;
};

TEST_F(MappedFileTest, TestAllocating) {
  std::string test_string =
      "alas, I have but one std::string to give for my std::cout";
  std::istringstream istr(test_string);
  // Map with memorymap=false allocates with kArchAlignment.
  std::unique_ptr<MappedFile> m(
      MappedFile::Map(istr, false, "", test_string.length()));
  ASSERT_TRUE(m);
  ASSERT_TRUE(m->data());
  EXPECT_EQ(
      0, reinterpret_cast<uintptr_t>(m->data()) % MappedFile::kArchAlignment);
  EXPECT_EQ(m->size(), test_string.size());
  EXPECT_EQ(m->AsSpan<std::byte>().size(), test_string.size());
  EXPECT_EQ(0, strncmp(test_string.c_str(), static_cast<const char*>(m->data()),
                       test_string.size()));
}

TEST_F(MappedFileTest, TestAllocateAlignment) {
  const std::string test_string =
      "alas, I have but one std::string to give for my std::cout";
  // Now allocate with some other alignments.
  for (int log_align = 0; log_align < 10; ++log_align) {
    const size_t align = size_t{1} << log_align;
    auto m = absl::WrapUnique(MappedFile::Allocate(test_string.size(), align));
    EXPECT_EQ(0, reinterpret_cast<uintptr_t>(m->data()) % align) << align;
    char* const region = static_cast<char*>(m->mutable_data());
    // Check that we can copy the string into the region without a segfault.
    std::copy_n(test_string.begin(), test_string.size(), region);
    EXPECT_EQ(0, strncmp(test_string.c_str(), region, test_string.size()));
  }
}

template <typename T>
void TestAllocateType() {
  const size_t align = alignof(T);
  std::unique_ptr<MappedFile> m =
      absl::WrapUnique(MappedFile::AllocateType<T>(3));
  EXPECT_EQ(0, reinterpret_cast<uintptr_t>(m->data()) % align) << align;
  EXPECT_EQ(m->size(), 3 * sizeof(T));
  absl::Span<T> region = m->AsMutableSpan<T>();
  ASSERT_EQ(region.size(), 3);
  region[0] = 10;
  region[1] = 20;
  region[2] = 30;
  absl::Span<const T> const_region = m->AsSpan<T>();
  ASSERT_EQ(const_region.size(), 3);
  EXPECT_EQ(10, const_region[0]);
  EXPECT_EQ(20, const_region[1]);
  EXPECT_EQ(30, const_region[2]);
}

TEST_F(MappedFileTest, TestAllocateTypes) {
  TestAllocateType<char>();
  TestAllocateType<int>();
  TestAllocateType<uint64_t>();
  TestAllocateType<double>();
  TestAllocateType<long double>();
}

TEST_F(MappedFileTest, TestMappingFile) {
  file::FileInStream input_stream(filename_);
  ASSERT_TRUE(input_stream) << "Could not open testdata file " << filename_;
  ASSERT_TRUE(input_stream.seekg(12));  // skip here, here!
  std::unique_ptr<MappedFile> m1(
      MappedFile::Map(input_stream, false, filename_, 21));
  ASSERT_TRUE(m1);
  ASSERT_TRUE(m1->data());
  EXPECT_EQ(0, strncmp("it is the beating of ",
                       static_cast<const char*>(m1->data()), 21))
      << static_cast<const char*>(m1->data());
  std::unique_ptr<MappedFile> m2(
      MappedFile::Map(input_stream, false, filename_, 18));
  ASSERT_TRUE(m2);
  ASSERT_TRUE(m2->data());
  EXPECT_EQ(0, strncmp("his hideous heart!",
                       static_cast<const char*>(m2->data()), 18))
      << '"' << static_cast<const char*>(m2->data()) << '"';
}

TEST_F(MappedFileTest, TestMappingGoogleFile) {
  file::FileInStream input_stream(filename_);
  ASSERT_TRUE(input_stream) << "Could not open testdata file " << filename_;
  ASSERT_TRUE(input_stream.seekg(12));  // skip here, here!
  std::unique_ptr<MappedFile> m1(
      MappedFile::Map(input_stream, false, filename_, 21));
  ASSERT_TRUE(m1);
  ASSERT_TRUE(m1->data());
  EXPECT_EQ(0, strncmp("it is the beating of ",
                       static_cast<const char*>(m1->data()), 21))
      << '"' << static_cast<const char*>(m1->data()) << '"';
  std::unique_ptr<MappedFile> m2(
      MappedFile::Map(input_stream, false, filename_, 18));
  ASSERT_TRUE(m2->data());
  EXPECT_EQ(0, strncmp("his hideous heart!",
                       static_cast<const char*>(m2->data()), 18))
      << '"' << static_cast<const char*>(m2->data()) << '"';
}

TEST_F(MappedFileTest, TestMappingFileDescriptor) {
  const ScopedFd fd = OpenReadOnly(filename_);
  ASSERT_NE(fd.fd, -1) << "Could not open testdata file " << filename_;
  std::unique_ptr<MappedFile> m1(
      MappedFile::MapFromFileDescriptor(fd.fd, /*pos=*/12, /*size=*/21));
  ASSERT_TRUE(m1);
  ASSERT_TRUE(m1->data());
  EXPECT_EQ(m1->size(), 21);
  EXPECT_EQ(m1->AsSpan<std::byte>().size(), 21);
  EXPECT_EQ(std::string(m1->AsSpan<char>().data(), m1->AsSpan<char>().size()),
            "it is the beating of ");
  std::unique_ptr<MappedFile> m2(
      MappedFile::MapFromFileDescriptor(fd.fd, /*pos=*/12 + 21, /*size=*/18));
  ASSERT_TRUE(m2);
  ASSERT_TRUE(m2->data());
  EXPECT_EQ(m2->size(), 18);
  EXPECT_EQ(std::string(m2->AsSpan<char>().data(), m2->AsSpan<char>().size()),
            "his hideous heart!");
}

TEST_F(MappedFileTest, TestMappingFileDescriptorFails) {
  std::unique_ptr<MappedFile> m1(
      MappedFile::MapFromFileDescriptor(-1, /*pos=*/12, /*size=*/21));
  EXPECT_TRUE(m1 == nullptr);
  const ScopedFd fd = OpenWriteOnlyTemp();
  ASSERT_NE(fd.fd, -1) << "Could not open file in temp dir";
  std::unique_ptr<MappedFile> m2(
      MappedFile::MapFromFileDescriptor(fd.fd, /*pos=*/0, /*size=*/12));
  // TODO: Following test only works on Linux and Windows. Fix.
#if defined(_WIN32) || defined(O_TMPFILE)
  EXPECT_TRUE(m2 == nullptr);
#endif  // _WIN32 || O_TMPFILE
}

TEST_F(MappedFileTest, TestMappingFileDescriptorOverflow) {
  const ScopedFd fd = OpenReadOnly(filename_);
  ASSERT_NE(fd.fd, -1) << "Could not open testdata file " << filename_;
  std::unique_ptr<MappedFile> m(MappedFile::MapFromFileDescriptor(
      fd.fd, /*pos=*/1, /*size=*/std::numeric_limits<size_t>::max()));
  EXPECT_EQ(m, nullptr);
}

TEST_F(MappedFileTest, TestNoSuchFile) {
  std::istringstream input_stream;
  std::unique_ptr<MappedFile> m1(
      MappedFile::Map(input_stream, false, "/dev/nosuchfile", 21));
  EXPECT_TRUE(!m1);
}

TEST_F(MappedFileTest, ReadPastEnd) {
  file::FileInStream input_stream(filename_);
  ASSERT_TRUE(input_stream) << "Could not open testdata file " << filename_;
  std::unique_ptr<MappedFile> m1(
      MappedFile::Map(input_stream, false, filename_, 1024));
  EXPECT_TRUE(!m1);
}

TEST_F(MappedFileTest, MapPastEndFails) {
  // heart.txt is 52 bytes; memory-mapping past EOF must fail cleanly instead
  // of returning a mapping that SIGBUSes on access past the backing file.
  {
    const ScopedFd fd = OpenReadOnly(filename_);
    ASSERT_NE(fd.fd, -1) << "Could not open testdata file " << filename_;
    EXPECT_EQ(absl::WrapUnique(MappedFile::MapFromFileDescriptor(
                  fd.fd, /*pos=*/0, /*size=*/53)),
              nullptr);
    EXPECT_EQ(absl::WrapUnique(MappedFile::MapFromFileDescriptor(
                  fd.fd, /*pos=*/40, /*size=*/20)),
              nullptr);
    EXPECT_EQ(absl::WrapUnique(MappedFile::MapFromFileDescriptor(
                  fd.fd, /*pos=*/52, /*size=*/1)),
              nullptr);
    EXPECT_EQ(absl::WrapUnique(MappedFile::MapFromFileDescriptor(
                  fd.fd, /*pos=*/100, /*size=*/1)),
              nullptr);
    EXPECT_EQ(absl::WrapUnique(MappedFile::MapFromFileDescriptor(
                  fd.fd, /*pos=*/0, /*size=*/8192)),
              nullptr);
    // Exact EOF boundary succeeds.
    auto exact = absl::WrapUnique(
        MappedFile::MapFromFileDescriptor(fd.fd, /*pos=*/0, /*size=*/52));
    ASSERT_NE(exact, nullptr);
    EXPECT_EQ(exact->size(), 52);
  }
  {
    file::FileInStream input_stream(filename_);
    ASSERT_TRUE(input_stream) << "Could not open testdata file " << filename_;
    EXPECT_EQ(absl::WrapUnique(MappedFile::Map(input_stream, /*memorymap=*/true,
                                               filename_, /*size=*/8192)),
              nullptr);
    // Out-of-range mmap request fails immediately without falling back to
    // allocating an arbitrarily large buffer.
    constexpr size_t kHugeSize =
        size_t{1} << (sizeof(size_t) > sizeof(uint32_t) ? 40 : 30);
    EXPECT_EQ(absl::WrapUnique(MappedFile::Map(input_stream, /*memorymap=*/true,
                                               filename_, kHugeSize)),
              nullptr);
  }
}

#ifndef _WIN32
TEST_F(MappedFileTest, MapFromFileDescriptorRejectsNonRegularFd) {
  int pipe_fds[2] = {-1, -1};
  ASSERT_EQ(::pipe(pipe_fds), 0) << strerror(errno);
  ScopedFd read_fd(pipe_fds[0]);
  ScopedFd write_fd(pipe_fds[1]);
  EXPECT_EQ(absl::WrapUnique(MappedFile::MapFromFileDescriptor(
                read_fd.fd, /*pos=*/0, /*size=*/1)),
            nullptr);
}
#endif  // _WIN32

TEST_F(MappedFileTest, EmptyAndBorrowedSpans) {
  auto empty = absl::WrapUnique(MappedFile::Allocate(0));
  ASSERT_NE(empty, nullptr);
  EXPECT_EQ(empty->size(), 0);
  EXPECT_TRUE(empty->AsSpan<char>().empty());
  EXPECT_TRUE(empty->AsMutableSpan<char>().empty());
  EXPECT_TRUE(empty->AsSpan<uint64_t>().empty());
  EXPECT_TRUE(empty->AsMutableSpan<uint64_t>().empty());

  char buf[4] = {'a', 'b', 'c', 'd'};
  auto borrowed = absl::WrapUnique(MappedFile::Borrow(buf + 1));
  ASSERT_NE(borrowed, nullptr);
  EXPECT_EQ(borrowed->size(), 0);
  EXPECT_TRUE(borrowed->AsSpan<char>().empty());
  EXPECT_TRUE(borrowed->AsMutableSpan<char>().empty());
  EXPECT_TRUE(borrowed->AsSpan<uint64_t>().empty());
  EXPECT_TRUE(borrowed->AsMutableSpan<uint64_t>().empty());
}

TEST_F(MappedFileTest, MapTypeReadsTypedAndOverAlignedElements) {
  struct alignas(32) AlignedBlock {
    uint64_t a;
    uint64_t b;
    uint64_t c;
    uint64_t d;
  };
  static_assert(sizeof(AlignedBlock) == 32);
  static_assert(alignof(AlignedBlock) == 32);

  // Reading typed values from a stream with memorymap=false.
  const uint64_t values[3] = {10, 20, 30};
  std::string raw(reinterpret_cast<const char*>(values), sizeof(values));
  {
    std::istringstream istr(raw);
    auto m = absl::WrapUnique(
        MappedFile::MapType<uint64_t>(istr, /*memorymap=*/false, "", 3));
    ASSERT_NE(m, nullptr);
    const absl::Span<const uint64_t> span = m->AsSpan<uint64_t>();
    ASSERT_EQ(span.size(), 3);
    EXPECT_EQ(span[0], 10);
    EXPECT_EQ(span[1], 20);
    EXPECT_EQ(span[2], 30);
  }

  // Zero-count MapType returns empty MappedFile without failing on mmap.
  {
    file::FileInStream input_stream(filename_);
    ASSERT_TRUE(input_stream);
    auto m = absl::WrapUnique(MappedFile::MapType<uint64_t>(
        input_stream, /*memorymap=*/true, filename_, 0));
    ASSERT_NE(m, nullptr);
    EXPECT_EQ(m->size(), 0);
    EXPECT_TRUE(m->AsSpan<uint64_t>().empty());
  }

  // Over-aligned type at an offset not aligned to 32 falls back to aligned
  // allocation so AsSpan<AlignedBlock>() succeeds.
  {
    file::FileInStream input_stream(filename_);
    ASSERT_TRUE(input_stream);
    ASSERT_TRUE(input_stream.seekg(16));
    auto m = absl::WrapUnique(MappedFile::MapType<AlignedBlock>(
        input_stream, /*memorymap=*/true, filename_, 1));
    ASSERT_NE(m, nullptr);
    EXPECT_EQ(reinterpret_cast<uintptr_t>(m->data()) % alignof(AlignedBlock),
              0);
    EXPECT_EQ(m->AsSpan<AlignedBlock>().size(), 1);
  }

  // Overflow in count * sizeof(T) returns nullptr.
  {
    std::istringstream istr(raw);
    constexpr size_t kOverflowCount =
        std::numeric_limits<size_t>::max() / sizeof(uint64_t) + 1;
    EXPECT_EQ(MappedFile::MapType<uint64_t>(istr, /*memorymap=*/false, "",
                                            kOverflowCount),
              nullptr);
  }
}

#if defined(GTEST_HAS_DEATH_TEST) &&                  \
    (!defined(NDEBUG) || ABSL_OPTION_HARDENED == 1 || \
     ABSL_OPTION_HARDENED == 2)
using MappedFileDeathTest = MappedFileTest;

TEST_F(MappedFileDeathTest, AsSpanRejectsNonMultipleSize) {
  auto m = absl::WrapUnique(MappedFile::Allocate(3));
  EXPECT_DEATH((void)m->AsSpan<uint32_t>(), "");
  EXPECT_DEATH((void)m->AsMutableSpan<uint32_t>(), "");
}

TEST_F(MappedFileDeathTest, AsSpanRejectsMisalignedMapping) {
  const ScopedFd fd = OpenReadOnly(filename_);
  ASSERT_NE(fd.fd, -1) << "Could not open testdata file " << filename_;
  // pos=12 is not 8-byte aligned, while size=16 is a multiple of
  // sizeof(uint64_t).
  auto m = absl::WrapUnique(
      MappedFile::MapFromFileDescriptor(fd.fd, /*pos=*/12, /*size=*/16));
  ASSERT_NE(m, nullptr);
  EXPECT_DEATH((void)m->AsSpan<uint64_t>(), "");
}

TEST_F(MappedFileDeathTest, MutableSpanRejectsReadOnlyMapping) {
  const ScopedFd fd = OpenReadOnly(filename_);
  ASSERT_NE(fd.fd, -1) << "Could not open testdata file " << filename_;
  auto m = absl::WrapUnique(
      MappedFile::MapFromFileDescriptor(fd.fd, /*pos=*/0, /*size=*/16));
  ASSERT_NE(m, nullptr);
  EXPECT_DEATH((void)m->AsMutableSpan<char>(), "");
  EXPECT_DEATH((void)m->AsMutableSpan<uint64_t>(), "");
}

TEST_F(MappedFileDeathTest, AllocateTypeRejectsOverflow) {
  constexpr size_t kOverflowCount =
      std::numeric_limits<size_t>::max() / sizeof(uint64_t) + 1;
  EXPECT_DEATH((void)MappedFile::AllocateType<uint64_t>(kOverflowCount), "");
}

TEST_F(MappedFileDeathTest, AllocateRejectsNonPowerOfTwoAlignment) {
  EXPECT_DEATH((void)MappedFile::Allocate(16, 0), "");
  EXPECT_DEATH((void)MappedFile::Allocate(16, 3), "");
}
#endif

}  // namespace
}  // namespace fst
