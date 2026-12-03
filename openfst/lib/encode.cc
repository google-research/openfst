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
// Definitions for encode table header.

#include "openfst/lib/encode.h"

#include <cstddef>
#include <cstdint>
#include <ios>
#include <istream>
#include <limits>
#include <ostream>

#include "absl/log/log.h"
#include "absl/strings/string_view.h"
#include "openfst/lib/util.h"

namespace fst {

bool EncodeTableHeader::Read(std::istream& strm, absl::string_view source) {
  int32_t magic_number = 0;
  if (!ReadType(strm, &magic_number)) {
    LOG(ERROR) << "EncodeTableHeader::Read: Read failed: " << source;
    return false;
  }
  switch (magic_number) {
    case internal::kEncodeMagicNumber: {
      ReadType(strm, &arctype_);
      ReadType(strm, &flags_);
      ReadType(strm, &size_);
      if (!strm) {
        LOG(ERROR) << "EncodeTableHeader::Read: Read failed: " << source;
        return false;
      }
      if (arctype_.empty()) {
        LOG(ERROR) << "EncodeTableHeader::Read: Empty arc type: " << source;
        strm.setstate(std::ios_base::failbit);
        return false;
      }
      break;
    }
    case internal::kEncodeDeprecatedMagicNumber: {
      LOG(ERROR) << "This old-style Encoder is written in a deprecated "
                    "format and will soon cease to be readable. Please read "
                    "and re-write it in order to be future-proof.";
      // TODO: Deprecated.
      arctype_.clear();
      uint32_t flags = 0;
      ReadType(strm, &flags);
      flags_ = flags;
      int64_t size = -1;
      ReadType(strm, &size);
      if (!strm || size < 0 ||
          static_cast<uint64_t>(size) > std::numeric_limits<size_t>::max()) {
        LOG(ERROR) << "EncodeTableHeader::Read: Read failed or invalid size ("
                   << size << "): " << source;
        if (!strm.fail()) strm.setstate(std::ios_base::failbit);
        return false;
      }
      size_ = static_cast<size_t>(size);
      break;
    }
    default: {
      LOG(ERROR) << "EncodeTableHeader::Read: Bad encode table header: "
                 << source;
      strm.setstate(std::ios_base::failbit);
      return false;
    }
  }
  return true;
}

bool EncodeTableHeader::Write(std::ostream& strm,
                              absl::string_view source) const {
  WriteType(strm, internal::kEncodeMagicNumber);
  WriteType(strm, arctype_);
  WriteType(strm, flags_);
  WriteType(strm, size_);
  strm.flush();
  if (!strm) {
    LOG(ERROR) << "EncodeTableHeader::Write: Write failed: " << source;
    return false;
  }
  return true;
}

}  // namespace fst
