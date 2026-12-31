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

#ifndef OPENFST_SCRIPT_REWEIGHT_H_
#define OPENFST_SCRIPT_REWEIGHT_H_

#include <tuple>
#include <vector>

#include "openfst/lib/mutable-fst.h"
#include "openfst/lib/properties.h"
#include "openfst/lib/reweight.h"
#include "openfst/lib/util.h"
#include "openfst/lib/weight.h"
#include "openfst/script/fst-class.h"
#include "openfst/script/script-impl.h"
#include "openfst/script/weight-class.h"

namespace fst {
namespace script {

using FstReweightArgs =
    std::tuple<MutableFstClass*, const std::vector<WeightClass>&, ReweightType>;

template <class Arc>
void Reweight(FstReweightArgs* args) {
  using Weight = typename Arc::Weight;
  MutableFst<Arc>* fst = std::get<0>(*args)->GetMutableFst<Arc>();
  if constexpr ((Weight::Properties() & (kLeftSemiring | kRightSemiring)) !=
                0) {
    const std::vector<WeightClass>& potentials = std::get<1>(*args);
    std::vector<Weight> typed_potentials;
    internal::CopyWeights(potentials, &typed_potentials);
    Reweight(fst, typed_potentials, std::get<2>(*args));
  } else {
    FSTERROR() << "Reweight: Weight must be left or right distributive: "
               << Weight::Type();
    fst->SetProperties(kError, kError);
  }
}

void Reweight(MutableFstClass* fst, const std::vector<WeightClass>& potentials,
              ReweightType reweight_type);

}  // namespace script
}  // namespace fst

#endif  // OPENFST_SCRIPT_REWEIGHT_H_
