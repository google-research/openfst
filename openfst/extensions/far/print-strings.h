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
// Outputs as strings the string FSTs in a finite-state archive.

#ifndef OPENFST_EXTENSIONS_FAR_PRINT_STRINGS_H_
#define OPENFST_EXTENSIONS_FAR_PRINT_STRINGS_H_

#include <cstdint>
#include <iomanip>
#include <ios>
#include <iostream>
#include <memory>
#include <ostream>
#include <sstream>
#include <string>

#include "absl/flags/declare.h"
#include "absl/flags/flag.h"
#include "absl/log/log.h"
#include "absl/strings/str_cat.h"
#include "openfst/extensions/far/far-reader.h"
#include "openfst/extensions/far/far-type.h"
#include "openfst/lib/arc.h"
#include "openfst/lib/file-util.h"
#include "openfst/lib/shortest-distance.h"
#include "openfst/lib/string.h"
#include "openfst/lib/symbol-table.h"
#include "openfst/lib/util.h"
#include "openfst/lib/weight.h"

ABSL_DECLARE_FLAG(std::string, far_field_separator);

namespace fst {

template <class Arc>
void PrintStrings(FarReader<Arc>& reader, FarEntryType entry_type,
                  TokenType token_type, const std::string& begin_key,
                  const std::string& end_key, bool print_key, bool print_weight,
                  const std::string& symbols_source, bool initial_symbols,
                  int32_t generate_sources, const std::string& source_prefix,
                  const std::string& source_suffix) {
  std::unique_ptr<const SymbolTable> syms;
  if (!symbols_source.empty()) {
    syms.reset(SymbolTable::ReadText(symbols_source,
                                     absl::GetFlag(FLAGS_fst_field_separator)));
    if (!syms) {
      LOG(ERROR) << "PrintStrings: Error reading symbol table "
                 << symbols_source;
      return;
    }
  }
  if (!begin_key.empty()) reader.Find(begin_key);
  std::string okey;
  int nrep = 0;
  for (int i = 1; !reader.Done(); reader.Next(), ++i) {
    const auto& key = reader.GetKey();
    if (!end_key.empty() && end_key < key) break;
    if (okey == key) {
      ++nrep;
    } else {
      nrep = 0;
    }
    okey = key;
    const auto* fst = reader.GetFst();
    if (i == 1 && initial_symbols && !syms && fst->InputSymbols()) {
      syms.reset(fst->InputSymbols()->Copy());
    }
    std::string str;
    VLOG(2) << "Handling key: " << key;
    const StringPrinter<Arc> printer(token_type,
                                     syms ? syms.get() : fst->InputSymbols(),
                                     /*omit_epsilon=*/false);
    printer(*fst, &str);
    if (entry_type == FarEntryType::LINE) {
      if (print_key) {
        std::cout << key << absl::GetFlag(FLAGS_far_field_separator)[0];
      }
      std::cout << str;
      if (print_weight) {
        using Weight = typename Arc::Weight;
        if constexpr ((Weight::Properties() & kRightSemiring) != 0 ||
                      (ReverseArc<Arc>::Weight::Properties() &
                       kRightSemiring) != 0) {
          std::cout << absl::GetFlag(FLAGS_far_field_separator)[0]
                    << ShortestDistance(*fst);
        } else {
          FSTERROR() << "PrintStrings: Printing weights requires Weight to be "
                     << "left or right distributive: " << Weight::Type();
          std::cout << absl::GetFlag(FLAGS_far_field_separator)[0]
                    << Weight::NoWeight();
        }
      }
      std::cout << '\n';
    } else if (entry_type == FarEntryType::FILE) {
      std::stringstream sstrm;
      if (generate_sources) {
        sstrm.fill('0');
        sstrm << std::right << std::setw(generate_sources) << i;
      } else {
        sstrm << key;
        if (nrep > 0) sstrm << "." << nrep;
      }
      std::string source;
      source = absl::StrCat(source_prefix, sstrm.str(), source_suffix);
      file::FileOutStream ostrm(source);
      if (!ostrm) {
        LOG(ERROR) << "PrintStrings: Can't open file: " << source;
        return;
      }
      ostrm << str;
      if (token_type == TokenType::SYMBOL) ostrm << "\n";
    }
  }
}

}  // namespace fst

#endif  // OPENFST_EXTENSIONS_FAR_PRINT_STRINGS_H_
