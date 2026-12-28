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
// FST utility inline definitions.

#ifndef OPENFST_LIB_UTIL_H_
#define OPENFST_LIB_UTIL_H_

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <ios>
#include <iostream>
#include <istream>
#include <iterator>
#include <limits>
#include <list>
#include <map>
#include <optional>
#include <ostream>
#include <set>
#include <sstream>
#include <streambuf>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "absl/base/log_severity.h"
#include "absl/base/macros.h"
#include "absl/base/nullability.h"
#include "absl/container/flat_hash_map.h"
#include "absl/flags/declare.h"
#include "absl/flags/flag.h"
#include "absl/log/log.h"
#include "absl/strings/has_absl_stringify.h"
#include "absl/strings/str_cat.h"
#include "absl/strings/str_split.h"
#include "absl/strings/string_view.h"
#include "absl/types/span.h"
#include "openfst/lib/file-util.h"
#include "openfst/lib/mapped-file.h"

// Utility for error handling.

ABSL_DECLARE_FLAG(bool, fst_error_fatal);

#define FSTERROR()                                                           \
  LOG(LEVEL(absl::GetFlag(FLAGS_fst_error_fatal) ? absl::LogSeverity::kFatal \
                                                 : absl::LogSeverity::kError))

namespace fst {

// Utility for type I/O.  For portability of serialized objects across
// architectures, care must be taken so that only fixed-size types (like
// `int32_t`) are used with `WriteType`/`ReadType`, not types that may differ in
// size depending on the architecture, such as `int`.  For `enum` types, a
// fixed-size base (like `enum E : int32_t`) should be used.  Objects are
// written and read in the host byte order, so will not be portable across
// different endiannesses.

namespace internal {
// Whether the scalar type is supported by `ReadType`/`WriteType`.
template <class T>
inline constexpr bool IsScalarIOTypeV =
    std::is_arithmetic_v<T> || std::is_enum_v<T>;

// Upper bound on bytes allocated per chunk (or reserved up front) when reading
// length-prefixed strings and containers from a stream.
inline constexpr size_t kMaxReadChunkBytes = 1 << 20;
}  // namespace internal

// Reads types from an input stream.

// Generic case.
template <class T, typename std::enable_if_t<std::is_class_v<T>, T>* = nullptr>
inline std::istream& ReadType(std::istream& strm, T* t) {
  return t->Read(strm);
}

// Numeric (boolean, integral, floating-point) or enum case.
template <class T,
          typename std::enable_if_t<internal::IsScalarIOTypeV<T>, T>* = nullptr>
inline std::istream& ReadType(std::istream& strm, T* t) {
  return strm.read(reinterpret_cast<char*>(t), sizeof(T));
}

// Numeric (boolean, integral, floating-point) or enum case only.
template <class T>
inline std::istream& ReadType(std::istream& strm, absl::Span<T> s) {
  static_assert(!std::is_const_v<T>, "Cannot read into a span of const type.");
  static_assert(internal::IsScalarIOTypeV<T>,
                "Type not supported for batch read.");
  if (s.empty()) return strm;
  ABSL_HARDENING_ASSERT(s.data() != nullptr);
  if (s.size() >
      static_cast<size_t>(std::numeric_limits<std::streamsize>::max()) /
          sizeof(T)) {
    strm.setstate(std::ios::failbit);
    return strm;
  }
  return strm.read(reinterpret_cast<char*>(s.data()),
                   static_cast<std::streamsize>(sizeof(T) * s.size()));
}

// Numeric (boolean, integral, floating-point) or enum case only.
template <class T>
inline std::istream& ReadType(std::istream& strm, size_t n, T* t) {
  static_assert(internal::IsScalarIOTypeV<T>,
                "Type not supported for batch read.");
  ABSL_HARDENING_ASSERT(n == 0 || t != nullptr);
  return ReadType(strm, absl::MakeSpan(t, n));
}

namespace internal {
// Reads a length-prefixed contiguous scalar container (`std::string` or
// `std::vector<T>`) in chunks bounded by `kMaxReadChunkBytes`.
template <typename SizeT, class C>
inline std::istream& ReadContiguousType(std::istream& strm, C* c) {
  static_assert(std::is_signed_v<SizeT> && std::is_integral_v<SizeT>,
                "SizeT must be a signed integral type.");
  c->clear();
  SizeT n = 0;
  ReadType(strm, &n);
  if (!strm || n == 0) return strm;
  if (n < 0 || static_cast<uint64_t>(n) > c->max_size()) {
    strm.setstate(std::ios::failbit);
    return strm;
  }
  const size_t count = static_cast<size_t>(n);
  constexpr size_t kMaxChunk =
      std::max<size_t>(1, kMaxReadChunkBytes / sizeof(typename C::value_type));
  for (size_t offset = 0; offset < count;) {
    const size_t chunk = std::min(count - offset, kMaxChunk);
    c->resize(offset + chunk);
    if (!ReadType(strm, absl::MakeSpan(c->data() + offset, chunk))) {
      c->clear();
      break;
    }
    offset += chunk;
  }
  return strm;
}
}  // namespace internal

// String case.
inline std::istream& ReadType(std::istream& strm, std::string* s) {
  return internal::ReadContiguousType<int32_t>(strm, s);
}

// Declares types that can be read from an input stream.
template <class... T>
std::istream& ReadType(std::istream& strm, std::vector<T...>* c);
template <class... T>
std::istream& ReadType(std::istream& strm, std::list<T...>* c);
template <class... T>
std::istream& ReadType(std::istream& strm, std::set<T...>* c);
template <class... T>
std::istream& ReadType(std::istream& strm, std::map<T...>* c);
template <class... T>
std::istream& ReadType(std::istream& strm, std::unordered_map<T...>* c);
template <class... T>
std::istream& ReadType(std::istream& strm, std::unordered_set<T...>* c);

// Pair case.
template <typename S, typename T>
inline std::istream& ReadType(std::istream& strm, std::pair<S, T>* p) {
  if (!ReadType(strm, &p->first)) return strm;
  ReadType(strm, &p->second);
  return strm;
}

template <typename S, typename T>
inline std::istream& ReadType(std::istream& strm, std::pair<const S, T>* p) {
  if (!ReadType(strm, const_cast<S*>(&p->first))) return strm;
  ReadType(strm, &p->second);
  return strm;
}

namespace internal {
template <class C, class ReserveFn>
std::istream& ReadContainerType(std::istream& strm, C* c, ReserveFn reserve) {
  c->clear();
  int64_t n = 0;
  ReadType(strm, &n);
  if (!strm || n == 0) return strm;
  using ValueType = typename C::value_type;
  if (n < 0 || static_cast<uint64_t>(n) > c->max_size()) {
    strm.setstate(std::ios::failbit);
    return strm;
  }
  constexpr int64_t kMaxReserve = std::max<int64_t>(
      1, static_cast<int64_t>(kMaxReadChunkBytes / sizeof(ValueType)));
  reserve(c, std::min(n, kMaxReserve));
  auto insert = std::inserter(*c, c->begin());
  for (int64_t i = 0; i < n; ++i) {
    ValueType value;
    if (!ReadType(strm, &value)) {
      c->clear();
      break;
    }
    *insert = std::move(value);
  }
  return strm;
}

// Generic vector case.
template <typename T, class A,
          typename std::enable_if_t<std::is_class_v<T>, T>* = nullptr>
inline std::istream& ReadVectorType(std::istream& strm, std::vector<T, A>* c) {
  return internal::ReadContainerType(
      strm, c, [](decltype(c) v, int64_t n) { v->reserve(n); });
}

// Vector of numerics (boolean, integral, floating-point, char) or enum case.
template <typename T, class A,
          typename std::enable_if_t<internal::IsScalarIOTypeV<T>, T>* = nullptr>
inline std::istream& ReadVectorType(std::istream& strm, std::vector<T, A>* c) {
  return ReadContiguousType<int64_t>(strm, c);
}
}  // namespace internal

template <class T, size_t N>
std::istream& ReadType(std::istream& strm, std::array<T, N>* c) {
  if constexpr (internal::IsScalarIOTypeV<T>) {
    ReadType(strm, absl::MakeSpan(*c));
  } else {
    for (auto& v : *c) {
      if (!strm) break;
      ReadType(strm, &v);
    }
  }
  return strm;
}

template <class... T>
std::istream& ReadType(std::istream& strm, std::vector<T...>* c) {
  return internal::ReadVectorType(strm, c);
}

template <class... T>
std::istream& ReadType(std::istream& strm, std::list<T...>* c) {
  return internal::ReadContainerType(strm, c, [](decltype(c) v, int64_t n) {});
}

template <class... T>
std::istream& ReadType(std::istream& strm, std::set<T...>* c) {
  return internal::ReadContainerType(strm, c, [](decltype(c) v, int64_t n) {});
}

template <class... T>
std::istream& ReadType(std::istream& strm, std::map<T...>* c) {
  return internal::ReadContainerType(strm, c, [](decltype(c) v, int64_t n) {});
}

template <class... T>
std::istream& ReadType(std::istream& strm, std::unordered_set<T...>* c) {
  return internal::ReadContainerType(
      strm, c, [](decltype(c) v, int64_t n) { v->reserve(n); });
}

template <class... T>
std::istream& ReadType(std::istream& strm, std::unordered_map<T...>* c) {
  return internal::ReadContainerType(
      strm, c, [](decltype(c) v, int64_t n) { v->reserve(n); });
}

// Writes types to an output stream.

// Generic case.
template <class T, typename std::enable_if<
                       std::is_class<T>::value &&
                           // `string_view` is handled separately below.
                           !std::is_convertible<T, absl::string_view>::value,
                       T>::type* = nullptr>
inline std::ostream& WriteType(std::ostream& strm, const T t) {
  t.Write(strm);
  return strm;
}

// Numeric (boolean, integral, floating-point) or enum case.
template <class T,
          typename std::enable_if_t<internal::IsScalarIOTypeV<T>, T>* = nullptr>
inline std::ostream& WriteType(std::ostream& strm, const T t) {
  return strm.write(reinterpret_cast<const char*>(&t), sizeof(T));
}

// Numeric (boolean, integral, floating-point) or enum case only.
template <class T>
inline std::ostream& WriteType(std::ostream& strm, absl::Span<T> s) {
  static_assert(internal::IsScalarIOTypeV<T>,
                "Type not supported for batch write.");
  if (s.empty()) return strm;
  ABSL_HARDENING_ASSERT(s.data() != nullptr);
  if (s.size() >
      static_cast<size_t>(std::numeric_limits<std::streamsize>::max()) /
          sizeof(T)) {
    strm.setstate(std::ios::failbit);
    return strm;
  }
  return strm.write(reinterpret_cast<const char*>(s.data()),
                    static_cast<std::streamsize>(sizeof(T) * s.size()));
}

// Numeric (boolean, integral, floating-point) or enum case only.
template <class T>
inline std::ostream& WriteType(std::ostream& strm, size_t n, const T* t) {
  static_assert(internal::IsScalarIOTypeV<T>,
                "Type not supported for batch write.");
  ABSL_HARDENING_ASSERT(n == 0 || t != nullptr);
  return WriteType(strm, absl::MakeConstSpan(t, n));
}

inline std::ostream& WriteType(std::ostream& strm, absl::string_view s) {
  int32_t ns = s.size();
  WriteType(strm, ns);
  return strm.write(s.data(), ns);
}

// Declares types that can be written to an output stream.

template <typename... T>
std::ostream& WriteType(std::ostream& strm, const std::vector<T...>& c);

template <typename... T>
std::ostream& WriteType(std::ostream& strm, const std::list<T...>& c);

template <typename... T>
std::ostream& WriteType(std::ostream& strm, const std::set<T...>& c);

template <typename... T>
std::ostream& WriteType(std::ostream& strm, const std::map<T...>& c);

template <typename... T>
std::ostream& WriteType(std::ostream& strm, const std::unordered_map<T...>& c);

template <typename... T>
std::ostream& WriteType(std::ostream& strm, const std::unordered_set<T...>& c);

// Pair case.
template <typename S, typename T>
inline std::ostream& WriteType(std::ostream& strm, const std::pair<S, T>& p) {
  WriteType(strm, p.first);
  WriteType(strm, p.second);
  return strm;
}

namespace internal {
template <class C>
std::ostream& WriteSequence(std::ostream& strm, const C& c) {
  for (const auto& e : c) {
    WriteType(strm, e);
  }
  return strm;
}

template <class C>
std::ostream& WriteContainer(std::ostream& strm, const C& c) {
  const int64_t n = c.size();
  WriteType(strm, n);
  if (!strm) return strm;
  WriteSequence(strm, c);
  return strm;
}
}  // namespace internal

template <class T, size_t N>
std::ostream& WriteType(std::ostream& strm, const std::array<T, N>& c) {
  return internal::WriteSequence(strm, c);
}

template <typename... T>
std::ostream& WriteType(std::ostream& strm, const std::vector<T...>& c) {
  return internal::WriteContainer(strm, c);
}

template <typename... T>
std::ostream& WriteType(std::ostream& strm, const std::list<T...>& c) {
  return internal::WriteContainer(strm, c);
}

template <typename... T>
std::ostream& WriteType(std::ostream& strm, const std::set<T...>& c) {
  return internal::WriteContainer(strm, c);
}

template <typename... T>
std::ostream& WriteType(std::ostream& strm, const std::map<T...>& c) {
  return internal::WriteContainer(strm, c);
}

template <typename... T>
std::ostream& WriteType(std::ostream& strm, const std::unordered_map<T...>& c) {
  return internal::WriteContainer(strm, c);
}

template <typename... T>
std::ostream& WriteType(std::ostream& strm, const std::unordered_set<T...>& c) {
  return internal::WriteContainer(strm, c);
}

// Non-owning streambuf that wraps contiguous memory (absl::string_view or
// absl::Span). Does not allocate or copy underlying data.
class SpanInStreamBuffer : public std::streambuf {
 public:
  explicit SpanInStreamBuffer(absl::string_view view) {
    Init(view.data(), view.size());
  }

  explicit SpanInStreamBuffer(const char* s) {
    Init(s, s != nullptr ? std::strlen(s) : 0);
  }

  explicit SpanInStreamBuffer(const std::string& s) {
    Init(s.data(), s.size());
  }

  SpanInStreamBuffer(std::string&&) = delete;

  explicit SpanInStreamBuffer(absl::Span<const char> span) {
    Init(span.data(), span.size());
  }

  explicit SpanInStreamBuffer(absl::Span<const uint8_t> span) {
    Init(reinterpret_cast<const char*>(span.data()), span.size());
  }

  SpanInStreamBuffer(const SpanInStreamBuffer&) = delete;
  SpanInStreamBuffer& operator=(const SpanInStreamBuffer&) = delete;
  SpanInStreamBuffer(SpanInStreamBuffer&&) = delete;
  SpanInStreamBuffer& operator=(SpanInStreamBuffer&&) = delete;

 protected:
  std::streamsize xsgetn(char_type* s, std::streamsize count) override {
    if (count <= 0) return 0;
    const std::streamsize available = egptr() - gptr();
    const std::streamsize to_read = std::min(count, available);
    if (to_read > 0) {
      std::memcpy(s, gptr(), static_cast<size_t>(to_read));
      setg(eback(), gptr() + to_read, egptr());
    }
    return to_read;
  }

  int_type underflow() override {
    if (gptr() < egptr()) {
      return traits_type::to_int_type(*gptr());
    }
    return traits_type::eof();
  }

  int_type pbackfail(int_type c = traits_type::eof()) override {
    if (gptr() <= eback()) return traits_type::eof();
    if (!traits_type::eq_int_type(c, traits_type::eof()) &&
        traits_type::to_char_type(c) != gptr()[-1]) {
      return traits_type::eof();
    }
    setg(eback(), gptr() - 1, egptr());
    return traits_type::not_eof(c);
  }

  std::streamsize showmanyc() override { return egptr() - gptr(); }

  pos_type seekoff(off_type off, std::ios_base::seekdir dir,
                   std::ios_base::openmode which = std::ios_base::in) override {
    if (!(which & std::ios_base::in)) return pos_type(off_type(-1));
    const off_type len = egptr() - eback();
    off_type base = 0;
    switch (dir) {
      case std::ios_base::beg:
        base = 0;
        break;
      case std::ios_base::cur:
        base = gptr() - eback();
        break;
      case std::ios_base::end:
        base = len;
        break;
      default:
        return pos_type(off_type(-1));
    }
    // Check `0 <= base + off <= len` without signed overflow or out-of-bounds
    // pointer arithmetic.
    if (off < -base || off > len - base) return pos_type(off_type(-1));
    const off_type pos = base + off;
    if (eback() != nullptr) {
      setg(eback(), eback() + pos, egptr());
    }
    return pos_type(pos);
  }

  pos_type seekpos(pos_type pos,
                   std::ios_base::openmode which = std::ios_base::in) override {
    return seekoff(off_type(pos), std::ios_base::beg, which);
  }

 private:
  void Init(const char* data, size_t size) {
    ABSL_HARDENING_ASSERT(size == 0 || data != nullptr);
    ABSL_HARDENING_ASSERT(
        size <=
        static_cast<size_t>(std::numeric_limits<std::streamsize>::max()));
    if (data == nullptr ||
        size >
            static_cast<size_t>(std::numeric_limits<std::streamsize>::max())) {
      setg(nullptr, nullptr, nullptr);
      return;
    }
    char* begin = const_cast<char*>(data);
    char* end = begin + size;
    setg(begin, begin, end);
  }
};

namespace internal {

// Base class ensuring that the streambuf is constructed before std::istream
// initializes its stream buffer pointer.
class SpanInStreamBase {
 protected:
  SpanInStreamBuffer buf_;

  explicit SpanInStreamBase(absl::string_view view) : buf_(view) {}
  explicit SpanInStreamBase(const char* s) : buf_(s) {}
  explicit SpanInStreamBase(const std::string& s) : buf_(s) {}
  SpanInStreamBase(std::string&&) = delete;
  explicit SpanInStreamBase(absl::Span<const char> span) : buf_(span) {}
  explicit SpanInStreamBase(absl::Span<const uint8_t> span) : buf_(span) {}
};

}  // namespace internal

// Drop-in zero-copy std::istream replacement for in-memory buffers (such as
// absl::string_view or absl::Span). Does not allocate or copy underlying data.
class SpanInStream : private internal::SpanInStreamBase, public std::istream {
 public:
  explicit SpanInStream(absl::string_view view)
      : internal::SpanInStreamBase(view), std::istream(&buf_) {}

  explicit SpanInStream(const char* s)
      : internal::SpanInStreamBase(s), std::istream(&buf_) {}

  explicit SpanInStream(const std::string& s)
      : internal::SpanInStreamBase(s), std::istream(&buf_) {}

  SpanInStream(std::string&&) = delete;

  explicit SpanInStream(absl::Span<const char> span)
      : internal::SpanInStreamBase(span), std::istream(&buf_) {}

  explicit SpanInStream(absl::Span<const uint8_t> span)
      : internal::SpanInStreamBase(span), std::istream(&buf_) {}

  SpanInStream(const SpanInStream&) = delete;
  SpanInStream& operator=(const SpanInStream&) = delete;
  SpanInStream(SpanInStream&&) = delete;
  SpanInStream& operator=(SpanInStream&&) = delete;

  SpanInStreamBuffer* rdbuf() const {
    return const_cast<SpanInStreamBuffer*>(&buf_);
  }
};

// Utilities for converting between int64_t or Weight and string.

// Parses a 64-bit signed integer in some base out of an input string. The
// string should consist only of digits (no prefixes such as "0x") and an
// optionally preceding minus. Returns a value iff the entirety of the string is
// consumed during integer parsing, otherwise returns `absl::nullopt`.
std::optional<int64_t> ParseInt64(absl::string_view s, int base = 10);

int64_t StrToInt64(absl::string_view s, absl::string_view source, size_t nline,
                   bool* absl_nullable error = nullptr);

template <typename Weight>
Weight StrToWeight(absl::string_view s) {
  Weight w;
  SpanInStream strm(s);
  strm >> w;
  if (!strm) {
    FSTERROR() << "StrToWeight: Bad weight: " << s;
    return Weight::NoWeight();
  }
  return w;
}

template <typename Weight>
std::string WeightToStr(Weight w) {
  if constexpr (absl::HasAbslStringify<Weight>::value) {
    return absl::StrCat(w);
  } else {
    std::ostringstream strm;
    strm.precision(9);
    strm << w;
    return strm.str();
  }
}

// Utilities for reading/writing integer pairs (typically labels).

template <typename I>
bool ReadIntPairs(absl::string_view source,
                  std::vector<std::pair<I, I>>* pairs) {
  file::FileInStream strm(std::string(source), std::ios_base::in);
  if (!strm) {
    LOG(ERROR) << "ReadIntPairs: Can't open file: " << source;
    return false;
  }
  const int kLineLen = 8096;
  char line[kLineLen];
  size_t nline = 0;
  pairs->clear();
  while (strm.getline(line, kLineLen)) {
    ++nline;
    std::vector<absl::string_view> col =
        absl::StrSplit(line, absl::ByAnyChar("\n\t "), absl::SkipEmpty());
    // empty line or comment?
    if (col.empty() || col[0].empty() || col[0][0] == '#') continue;
    if (col.size() != 2) {
      LOG(ERROR) << "ReadIntPairs: Bad number of columns, "
                 << "file = " << source << ", line = " << nline;
      return false;
    }
    bool err;
    I i1 = StrToInt64(col[0], source, nline, &err);
    if (err) return false;
    I i2 = StrToInt64(col[1], source, nline, &err);
    if (err) return false;
    pairs->emplace_back(i1, i2);
  }
  return true;
}

template <typename I>
bool WriteIntPairs(absl::string_view source,
                   const std::vector<std::pair<I, I>>& pairs) {
  file::FileOutStream fstrm;
  if (!source.empty()) {
    fstrm.open(std::string(source));
    if (!fstrm) {
      LOG(ERROR) << "WriteIntPairs: Can't open file: " << source;
      return false;
    }
  }
  std::ostream& ostrm = fstrm.is_open() ? fstrm : std::cout;
  for (const auto& pair : pairs) {
    ostrm << pair.first << "\t" << pair.second << "\n";
  }
  return !!ostrm;
}

// Utilities for reading/writing label pairs.

template <typename Label>
bool ReadLabelPairs(absl::string_view source,
                    std::vector<std::pair<Label, Label>>* pairs) {
  return ReadIntPairs(source, pairs);
}

template <typename Label>
bool WriteLabelPairs(absl::string_view source,
                     const std::vector<std::pair<Label, Label>>& pairs) {
  return WriteIntPairs(source, pairs);
}

// Utilities for converting a type name to a legal C symbol.

void ConvertToLegalCSymbol(std::string* s);

// Utilities for stream I/O.

// Helper template for printing labeled fields to output streams.
template <typename T>
inline void PrintField(std::ostream& ostrm, absl::string_view label,
                       const T& value, int width = 50) {
  ostrm.width(width);
  ostrm << label << value << '\n';
}

bool AlignInput(std::istream& strm, size_t align = MappedFile::kArchAlignment);
bool AlignOutput(std::ostream& strm, size_t align = MappedFile::kArchAlignment);

// An associative container for which testing membership is faster than an STL
// set if members are restricted to an interval that excludes most non-members.
// A Key must have ==, !=, and < operators defined. Element NoKey should be a
// key that marks an uninitialized key and is otherwise unused. Find() returns
// an STL const_iterator to the match found, otherwise it equals End().
template <class Key, Key NoKey>
class CompactSet {
 public:
  using const_iterator = typename std::set<Key>::const_iterator;

  CompactSet() : min_key_(NoKey), max_key_(NoKey) {}

  CompactSet(const CompactSet&) = default;

  void Insert(Key key) {
    set_.insert(key);
    if (min_key_ == NoKey || key < min_key_) min_key_ = key;
    if (max_key_ == NoKey || max_key_ < key) max_key_ = key;
  }

  void Erase(Key key) {
    set_.erase(key);
    if (set_.empty()) {
      min_key_ = max_key_ = NoKey;
    } else if (key == min_key_) {
      ++min_key_;
    } else if (key == max_key_) {
      --max_key_;
    }
  }

  void Clear() {
    set_.clear();
    min_key_ = max_key_ = NoKey;
  }

  const_iterator Find(Key key) const {
    if (min_key_ == NoKey || key < min_key_ || max_key_ < key) {
      return set_.end();
    } else {
      return set_.find(key);
    }
  }

  bool Member(Key key) const {
    if (min_key_ == NoKey || key < min_key_ || max_key_ < key) {
      return false;  // out of range
    } else if (min_key_ != NoKey && max_key_ + 1 == min_key_ + set_.size()) {
      return true;  // dense range
    } else {
      return set_.count(key);
    }
  }

  const_iterator Begin() const { return set_.begin(); }

  const_iterator End() const { return set_.end(); }

  // All stored keys are greater than or equal to this value.
  Key LowerBound() const { return min_key_; }

  // All stored keys are less than or equal to this value.
  Key UpperBound() const { return max_key_; }

 private:
  std::set<Key> set_;
  Key min_key_;
  Key max_key_;

  void operator=(const CompactSet&) = delete;
};

}  // namespace fst

namespace fst {

template <class... T>
std::istream& ReadType(std::istream& strm, absl::flat_hash_map<T...>* c) {
  return internal::ReadContainerType(
      strm, c, [](decltype(c) v, int64_t n) { v->reserve(n); });
}

template <typename... T>
std::ostream& WriteType(std::ostream& strm,
                        const absl::flat_hash_map<T...>& c) {
  return internal::WriteContainer(strm, c);
}

// Increase buffer position to an equivalent state as the ostream. This assumes
// the buffer position is at 0. Returns the offset applied to the buffer
// position, or -1 if there was an error.
int AlignBufferWithOutputStream(std::ostream& strm, std::ostringstream& buffer,
                                size_t align = MappedFile::kArchAlignment);

}  // namespace fst

#endif  // OPENFST_LIB_UTIL_H_
