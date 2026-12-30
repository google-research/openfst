# Push

## Description

This operation produces an equivalent transducer by pushing the weights and/or
the labels towards the initial state or towards the final states.

### Weight pushing

When pushing weights towards the initial state, the sum of the weight of the
outgoing transitions and final weight at any non-initial state is equal to $1$
in the resulting machine. When pushing weights towards the final states, the sum
of the weight of the incoming transitions at any state is equal to $1$.

Pushing weights towards the initial state (`REWEIGHT_TO_INITIAL`) requires a
weakly left-divisible [left semiring](weight_requirements.md) (`kLeftSemiring`)
that is $k$-closed on cycles, along with `Plus`, `Times`,
`Divide(..., DIVIDE_LEFT)`, `Reverse()`, `ApproxEqual`, `Member()`, and
`NoWeight()`. Pushing weights towards the final states (`REWEIGHT_TO_FINAL`)
requires a weakly right-divisible [right semiring](weight_requirements.md)
(`kRightSemiring`) that is $k$-closed on cycles, along with `Plus`, `Times`,
`Divide(..., DIVIDE_RIGHT)`, `ApproxEqual`, `Member()`, and `NoWeight()` (the
destructive `Push(fst, type, ...)` overload still instantiates `Reverse()` at
compile time because `type` is a runtime parameter; constructive
`Push<Arc, REWEIGHT_TO_FINAL>` avoids instantiating `Reverse()`, though
`GallicWeight` still requires the `Weight::ReverseWeight` type alias).

### Label pushing

Pushing labels towards the initial state consists in minimizing at every state
the length of the longest common prefix of the output labels of the outgoing
paths. Pushing labels towards the final states consists in minimizing at every
state the length of the longest common suffix of the output labels of the
incoming paths.

Even without `kPushWeights`, label pushing (`kPushLabels`) lifts the FST into
`GallicWeight` (requiring `Weight::ReverseWeight` at compile time), runs
[ShortestDistance](shortest_distance.md) and [Reweight](reweight.md), and
factors with `FactorWeightFst` (and `FromGallicMapper`, which uses
`operator<<`). It therefore requires `Quantize()`, `Hash()`, and `operator<<`,
in addition to the directional semiring, `Divide`, and `ShortestDistance`
requirements above. Because `ptype` is checked at runtime, the constructive
`Push<Arc, rtype>` overload instantiates this `GallicWeight` path even when
`kPushLabels` is not set; only destructive `Push(fst, ...)` avoids it.

## Usage

```cpp
inline constexpr uint8_t kPushWeights = 0x01;
inline constexpr uint8_t kPushLabels = 0x02;

enum ReweightType { REWEIGHT_TO_INITIAL, REWEIGHT_TO_FINAL };

template <class Arc>
void Push(MutableFst<Arc> *fst, ReweightType type = REWEIGHT_TO_INITIAL,
          float delta = kShortestDelta, bool remove_total_weight = false);

template <class Arc, ReweightType rtype>
void Push(const Fst<Arc> &ifst, MutableFst<Arc> *ofst, uint8_t ptype,
          float delta = kShortestDelta);
```

```bash
fstpush [--opts] a.fst out.fst
    --to_final: type = bool, default = false
      Push/reweight to final (vs. to initial) states
    --push_labels: type = bool, default = false
      Push output labels
    --push_weights: type = bool, default = false
      Push weights
```

## Examples

### A:

![Input FST A.](images/push1.jpg)

### Push weights of A to initial state:

![Result of pushing weights to the initial state.](images/push2.jpg)

```bash
Push<Arc, REWEIGHT_TO_INITIAL>(A, &B, kPushWeights);
fstpush --push_weights a.fst out.fst
```

### Push labels of A to initial state:

![Result of pushing labels to the initial state.](images/push3.jpg)

```bash
Push<Arc, REWEIGHT_TO_INITIAL>(A, &B, kPushLabels);
fstpush --push_labels a.fst out.fst
```

### Push weights and labels of A to final states

![Result of pushing weights and labels to the final state.](images/push4.jpg)

```bash
Push<Arc, REWEIGHT_TO_FINAL>(A, &B, kPushWeights|kPushLabels);
fstpush --push_weights --push_labels --to_final a.fst out.fst
```

## Complexity

`Push:`

*   **Weight pushing:**

*   Time:

*   Acyclic: $O(V + E)$

*   Tropical semiring: $O(V \log V + E)$

*   General: *exponential*

*   Space: $O(V + E)$

*   **Label pushing:**

*   Time: *polynomial*

*   Space: $O(V^2 + E)$

where $V$ = # of states and $E$ = # of arcs.
