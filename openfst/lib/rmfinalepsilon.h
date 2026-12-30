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
// Function to remove of final states that have epsilon-only input arcs.

#ifndef OPENFST_LIB_RMFINALEPSILON_H_
#define OPENFST_LIB_RMFINALEPSILON_H_

#include <cstdint>
#include <vector>

#include "absl/container/flat_hash_set.h"
#include "openfst/lib/cc-visitors.h"
#include "openfst/lib/connect.h"
#include "openfst/lib/dfs-visit.h"
#include "openfst/lib/fst.h"
#include "openfst/lib/mutable-fst.h"
#include "openfst/lib/weight.h"

namespace fst {

// Removes final states that have epsilon-only input arcs.
//
// Weight requirements: Requires Times, Zero(), operator==, and operator!=;
// additionally requires Plus when kLeftSemiring is set (merging multiple
// final-epsilon arcs into a state's final weight; when kLeftSemiring is not
// set, at most one final-epsilon arc is folded into a non-final state).
template <class Arc>
void RmFinalEpsilon(MutableFst<Arc>* fst) {
  using StateId = typename Arc::StateId;
  using Weight = typename Arc::Weight;
  if (fst->Start() == kNoStateId) {
    fst->DeleteStates();
    return;
  }
  // Determines the coaccesibility of states.
  std::vector<bool> access;
  std::vector<bool> coaccess;
  uint64_t props = 0;
  SccVisitor<Arc> scc_visitor(nullptr, &access, &coaccess, &props);
  DfsVisit(*fst, &scc_visitor);
  // Finds potential list of removable final states. These are final states that
  // have no outgoing transitions or final states that have a non-coaccessible
  // future.
  absl::flat_hash_set<StateId> finals;
  for (StateIterator<Fst<Arc>> siter(*fst); !siter.Done(); siter.Next()) {
    const auto s = siter.Value();
    if (fst->Final(s) != Weight::Zero()) {
      bool future_coaccess = false;
      for (ArcIterator<Fst<Arc>> aiter(*fst, s); !aiter.Done(); aiter.Next()) {
        const auto& arc = aiter.Value();
        if (coaccess[arc.nextstate]) {
          future_coaccess = true;
          break;
        }
      }
      if (!future_coaccess) finals.insert(s);
    }
  }
  // Moves the final weight.
  std::vector<Arc> arcs;
  for (StateIterator<Fst<Arc>> siter(*fst); !siter.Done(); siter.Next()) {
    const auto s = siter.Value();
    auto weight = fst->Final(s);
    arcs.clear();
    for (ArcIterator<Fst<Arc>> aiter(*fst, s); !aiter.Done(); aiter.Next()) {
      const auto& arc = aiter.Value();
      // Next state is in the list of finals.
      if (finals.find(arc.nextstate) != finals.end()) {
        // Sums up all epsilon arcs if the semiring is left distributive.
        // When left distributivity does not hold, at most one arc can be
        // removed.
        if constexpr (Weight::Properties() & kLeftSemiring) {
          if (arc.ilabel == 0 && arc.olabel == 0) {
            weight = Plus(Times(arc.weight, fst->Final(arc.nextstate)), weight);
          } else {
            arcs.push_back(arc);
          }
        } else if (arc.ilabel == 0 && arc.olabel == 0 &&
                   weight == Weight::Zero()) {
          weight = Times(arc.weight, fst->Final(arc.nextstate));
        } else {
          arcs.push_back(arc);
        }
      } else {
        arcs.push_back(arc);
      }
    }
    // If some arcs (epsilon arcs) were deleted, delete all arcs and add back
    // only the non-epsilon arcs.
    if (arcs.size() < fst->NumArcs(s)) {
      fst->DeleteArcs(s);
      fst->SetFinal(s, weight);
      for (const auto& arc : arcs) fst->AddArc(s, arc);
    }
  }
  Connect(fst);
}

}  // namespace fst

#endif  // OPENFST_LIB_RMFINALEPSILON_H_
