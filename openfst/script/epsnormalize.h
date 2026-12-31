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

#ifndef OPENFST_SCRIPT_EPSNORMALIZE_H_
#define OPENFST_SCRIPT_EPSNORMALIZE_H_

#include <tuple>

#include "openfst/lib/epsnormalize.h"
#include "openfst/lib/fst.h"
#include "openfst/lib/mutable-fst.h"
#include "openfst/lib/properties.h"
#include "openfst/lib/util.h"
#include "openfst/lib/weight.h"
#include "openfst/script/fst-class.h"

namespace fst {
namespace script {

using FstEpsNormalizeArgs =
    std::tuple<const FstClass&, MutableFstClass*, EpsNormalizeType>;

template <class Arc>
void EpsNormalize(FstEpsNormalizeArgs* args) {
  using Weight = typename Arc::Weight;
  const Fst<Arc>& ifst = *std::get<0>(*args).GetFst<Arc>();
  MutableFst<Arc>* ofst = std::get<1>(*args)->GetMutableFst<Arc>();
  if constexpr ((Weight::Properties() & kRightSemiring) != 0) {
    EpsNormalize(ifst, ofst, std::get<2>(*args));
  } else {
    FSTERROR() << "EpsNormalize: Weight needs to be right distributive: "
               << Weight::Type();
    ofst->SetProperties(kError, kError);
  }
}

void EpsNormalize(const FstClass& ifst, MutableFstClass* ofst,
                  EpsNormalizeType norm_type = EPS_NORM_INPUT);

}  // namespace script
}  // namespace fst

#endif  // OPENFST_SCRIPT_EPSNORMALIZE_H_
