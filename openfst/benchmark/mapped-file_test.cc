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

#include <fcntl.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <io.h>
#include <windows.h>
#else
#include <unistd.h>
#endif

#include <cerrno>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ios>
#include <memory>
#include <string>

#include "openfst/compat/file_path.h"
#include "gtest/gtest.h"
#include "absl/flags/flag.h"
#include "absl/log/check.h"
#include "absl/log/die_if_null.h"
#include "absl/memory/memory.h"
#include "benchmark/benchmark.h"
#include "openfst/lib/const-fst.h"
#include "openfst/lib/file-util.h"
#include "openfst/lib/fst.h"

ABSL_FLAG(std::string, small_file,
          "openfst/benchmark/testdata/string.fst",
          "Small FST file for MappedFile benchmarks");
ABSL_FLAG(std::string, medium_file,
          "openfst/benchmark/testdata/serialize.fst",
          "Medium FST file for MappedFile benchmarks");

namespace fst {
namespace {

struct ScopedFd {
  explicit ScopedFd(int fd) : fd(fd) {}
  ScopedFd(const ScopedFd&) = delete;
  ScopedFd& operator=(const ScopedFd&) = delete;
  ~ScopedFd() {
    if (fd != -1) {
#ifdef _WIN32
      ::_close(fd);
#else
      ::close(fd);
#endif
    }
  }
  const int fd;
};

struct ScopedTempFile {
  ScopedTempFile() {
#ifdef _WIN32
    char temp_dir[MAX_PATH];
    const DWORD dir_len = GetTempPathA(sizeof(temp_dir), temp_dir);
    CHECK_GT(dir_len, 0) << "GetTempPathA failed: " << GetLastError();
    char temp_file[MAX_PATH];
    CHECK_NE(GetTempFileNameA(temp_dir, "mfb", /*uUnique=*/0, temp_file), 0)
        << "GetTempFileNameA failed: " << GetLastError();
    path = temp_file;
#else
    dir = JoinPathRespectAbsolute(::testing::TempDir(),
                                        "mapped_file_bench_XXXXXX");
    CHECK(::mkdtemp(dir.data()) != nullptr)
        << "mkdtemp failed: " << std::strerror(errno);
    path = JoinPathRespectAbsolute(dir, "const.fst");
#endif
  }
  ScopedTempFile(const ScopedTempFile&) = delete;
  ScopedTempFile& operator=(const ScopedTempFile&) = delete;
  ~ScopedTempFile() {
    if (!path.empty()) std::remove(path.c_str());
#ifndef _WIN32
    if (!dir.empty()) ::rmdir(dir.c_str());
#endif
  }

  std::string dir;
  std::string path;
};

ScopedFd OpenReadOnly(const std::string& filename) {
#ifdef _WIN32
  return ScopedFd(::_open(filename.c_str(), _O_RDONLY));
#else
  return ScopedFd(::open(filename.c_str(), O_RDONLY));
#endif
}

size_t GetFdSize(int fd) {
#ifdef _WIN32
  struct __stat64 st = {};
  CHECK_EQ(::_fstat64(fd, &st), 0) << "fstat failed: " << std::strerror(errno);
#else
  struct stat st = {};
  CHECK_EQ(::fstat(fd, &st), 0) << "fstat failed: " << std::strerror(errno);
#endif
  CHECK_GT(st.st_size, 0) << "Empty file";
  return static_cast<size_t>(st.st_size);
}

void BenchmarkMapFromFileDescriptor(benchmark::State& state,
                                    const std::string& rel_path) {
  const std::string path =
      JoinPathRespectAbsolute(std::string("."), rel_path);
  const ScopedFd fd = OpenReadOnly(path);
  CHECK_NE(fd.fd, -1) << "Failed to open " << path;
  const size_t size = GetFdSize(fd.fd);

  for (auto _ : state) {
    auto mf = absl::WrapUnique(
        MappedFile::MapFromFileDescriptor(fd.fd, /*pos=*/0, size));
    CHECK_NE(mf, nullptr);
    benchmark::DoNotOptimize(mf->data());
  }
}

void BM_MapFromFileDescriptorSmall(benchmark::State& state) {
  BenchmarkMapFromFileDescriptor(state, absl::GetFlag(FLAGS_small_file));
}
BENCHMARK(BM_MapFromFileDescriptorSmall);

void BM_MapFromFileDescriptorMedium(benchmark::State& state) {
  BenchmarkMapFromFileDescriptor(state, absl::GetFlag(FLAGS_medium_file));
}
BENCHMARK(BM_MapFromFileDescriptorMedium);

void BM_MapStreamMmap(benchmark::State& state) {
  const std::string path = JoinPathRespectAbsolute(
      std::string("."), absl::GetFlag(FLAGS_medium_file));
  file::FileInStream strm(path, std::ios_base::in | std::ios_base::binary);
  CHECK(strm) << "Failed to open " << path;
  strm.seekg(0, std::ios_base::end);
  const std::streamoff file_size = strm.tellg();
  CHECK_GT(file_size, 0) << "Empty or unseekable file " << path;
  const size_t size = static_cast<size_t>(file_size);

  for (auto _ : state) {
    strm.seekg(0, std::ios_base::beg);
    auto mf =
        absl::WrapUnique(MappedFile::Map(strm, /*memorymap=*/true, path, size));
    CHECK_NE(mf, nullptr);
    benchmark::DoNotOptimize(mf->data());
  }
}
BENCHMARK(BM_MapStreamMmap);

void BM_ReadConstFstMmap(benchmark::State& state) {
  const std::string src_path = JoinPathRespectAbsolute(
      std::string("."), absl::GetFlag(FLAGS_medium_file));
  std::unique_ptr<const StdFst> src(ABSL_DIE_IF_NULL(StdFst::Read(src_path)));
  const ScopedTempFile const_file;
  {
    file::FileOutStream out(const_file.path,
                            std::ios_base::out | std::ios_base::binary);
    CHECK(out) << "Failed to create " << const_file.path;
    FstWriteOptions write_opts;
    write_opts.align = true;
    CHECK(StdConstFst::WriteFst(*src, out, write_opts));
  }

  FstReadOptions read_opts(const_file.path);
  read_opts.mode = FstReadOptions::MAP;
  file::FileInStream strm(const_file.path,
                          std::ios_base::in | std::ios_base::binary);
  CHECK(strm) << "Failed to open " << const_file.path;

  for (auto _ : state) {
    strm.seekg(0, std::ios_base::beg);
    std::unique_ptr<StdConstFst> fst(StdConstFst::Read(strm, read_opts));
    CHECK_NE(fst, nullptr);
    benchmark::DoNotOptimize(fst->NumStates());
  }
}
BENCHMARK(BM_ReadConstFstMmap);

}  // namespace
}  // namespace fst
