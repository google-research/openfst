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

#ifndef OPENFST_SCRIPT_PUSH_H_
#define OPENFST_SCRIPT_PUSH_H_

#include <cstdint>
#include <tuple>

#include "openfst/lib/fst.h"
#include "openfst/lib/mutable-fst.h"
#include "openfst/lib/properties.h"
#include "openfst/lib/push.h"
#include "openfst/lib/reweight.h"
#include "openfst/lib/shortest-distance.h"
#include "openfst/lib/util.h"
#include "openfst/lib/weight.h"
#include "openfst/script/fst-class.h"

namespace fst {
namespace script {

using FstPushArgs1 = std::tuple<MutableFstClass*, ReweightType, float, bool>;

template <class Arc>
void Push(FstPushArgs1* args) {
  using Weight = typename Arc::Weight;
  MutableFst<Arc>* fst = std::get<0>(*args)->GetMutableFst<Arc>();
  if constexpr ((Weight::Properties() & (kLeftSemiring | kRightSemiring)) !=
                0) {
    Push(fst, std::get<1>(*args), std::get<2>(*args), std::get<3>(*args));
  } else {
    FSTERROR() << "Push: Weight must be left or right distributive: "
               << Weight::Type();
    fst->SetProperties(kError, kError);
  }
}

using FstPushArgs2 =
    std::tuple<const FstClass&, MutableFstClass*, uint8_t, ReweightType, float>;

template <class Arc>
void Push(FstPushArgs2* args) {
  using Weight = typename Arc::Weight;
  const Fst<Arc>& ifst = *std::get<0>(*args).GetFst<Arc>();
  MutableFst<Arc>* ofst = std::get<1>(*args)->GetMutableFst<Arc>();
  switch (std::get<3>(*args)) {
    case REWEIGHT_TO_FINAL: {
      if constexpr ((Weight::Properties() & kRightSemiring) != 0) {
        Push<Arc, REWEIGHT_TO_FINAL>(ifst, ofst, std::get<2>(*args),
                                     std::get<4>(*args));
      } else {
        FSTERROR() << "Push: Pushing to the final states requires Weight to "
                   << "be right distributive: " << Weight::Type();
        ofst->SetProperties(kError, kError);
      }
      return;
    }
    case REWEIGHT_TO_INITIAL: {
      if constexpr ((Weight::Properties() & kLeftSemiring) != 0) {
        Push<Arc, REWEIGHT_TO_INITIAL>(ifst, ofst, std::get<2>(*args),
                                       std::get<4>(*args));
      } else {
        FSTERROR() << "Push: Pushing to the initial state requires Weight to "
                   << "be left distributive: " << Weight::Type();
        ofst->SetProperties(kError, kError);
      }
      return;
    }
  }
}

void Push(MutableFstClass* fst, ReweightType type = REWEIGHT_TO_INITIAL,
          float delta = kShortestDelta, bool remove_total_weight = false);

void Push(const FstClass& ifst, MutableFstClass* ofst, uint8_t flags,
          ReweightType rew_type, float delta = kShortestDelta);

}  // namespace script
}  // namespace fst

#endif  // OPENFST_SCRIPT_PUSH_H_
