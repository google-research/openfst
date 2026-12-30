# FST Weight Requirements

Built-in OpenFst weights satisfy the
[full weight contract](#full-weight-contract) below. A custom weight class
targeting only a subset of operations needs only the
[baseline container and I/O requirements](#baseline-container-and-io-requirements)
plus the algebraic and helper operations those algorithms use (including methods
instantiated at compile time on unused runtime branches; see
[Implementation notes for custom weights](#implementation-notes-for-custom-weights)).

## Baseline container and I/O requirements

Even purely structural FST storage (`Fst<Arc>`, `MutableFst<Arc>`) and basic
inspection require a baseline set of methods:

*   Default, copy, and move constructors plus copy and move assignment
    (`operator=`).
*   `static const std::string& Type()`: returns a unique name for serialization
    and diagnostics.
*   `static constexpr uint64_t Properties()`: returns a bitmask of algebraic
    properties that hold (exposed as compile-time traits via
    `IsIdempotent<Weight>` and `IsPath<Weight>`).
*   `Zero()` and `One()`: non-final sentinel / annihilator and multiplicative
    identity / default final weight.
*   `operator==` and `operator!=`: equality comparison, used by
    `VectorFst::SetFinal` and `AddArc` via property updates, property checks,
    [Connect](connect.md), [Encode](encode_decode.md),
    [Isomorphic](isomorphic.md), and `ArcUniqueMapper`.
*   `Member()` and `NoWeight()`: set-membership predicate and a static member
    function returning a non-member element used to signal an error.
*   `Read(std::istream&)` and `Write(std::ostream&)`: binary serialization for
    FSTs and `EncodeMapper`.
*   `operator<<` and `operator>>`: text I/O, used by text FST printing and
    reading, `ArcTpl::operator<<`, and `VLOG` diagnostics in [Equal](equal.md),
    [Isomorphic](isomorphic.md), and [RandEquivalent](rand_equivalent.md).

## Full weight contract

In addition to the
[baseline container and I/O requirements](#baseline-container-and-io-requirements),
a full `Weight` class must provide binary functions `Plus` and `Times` (often
denoted $\oplus$ and $\otimes$, with `Zero()` and `One()` denoted $0$ and
$1$ in [semiring](glossary.md#semiring) notation), forming (at least) a left
or right semiring:

*   `Plus`: associative, commutative, and has `Zero()` as its identity.
*   `Times`: associative, has `One()` as its identity, distributes w.r.t.
    `Plus`, and has `Zero()` as an annihilator:
    $\text{Times}(\text{Zero}(), a) = \text{Zero}()$ and
    $\text{Times}(a, \text{Zero}()) = \text{Zero}()$.

A left semiring distributes on the left; a right semiring distributes on the
right.

The full contract also defines:

*   `Hash()`: maps weight to `size_t`.
*   `ApproxEqual`: approximate equality (for inexact weights).
*   `Quantize()`: quantizes w.r.t. delta (for inexact weights).
*   `Divide`: for all $a, b, a', b', c$:
    *   *Left semiring*: if $\text{Times}(a, b) = c$,
        $b' = \text{Divide}(c, a, \mathtt{DIVIDE\_LEFT})$, and
        $b'.\text{Member}()$, then $\text{Times}(a, b') = c$.
    *   *Right semiring*: if $\text{Times}(a, b) = c$,
        $a' = \text{Divide}(c, b, \mathtt{DIVIDE\_RIGHT})$, and
        $a'.\text{Member}()$, then $\text{Times}(a', b) = c$.
    *   *Commutative semiring*:
        $\text{Divide}(c, a) = \text{Divide}(c, a, \mathtt{DIVIDE\_ANY})$
        $= \text{Divide}(c, a, \mathtt{DIVIDE\_LEFT})$
        $= \text{Divide}(c, a, \mathtt{DIVIDE\_RIGHT})$, and if
        $\text{Times}(a, b) = c$,
        $b' = \text{Divide}(c, a, \mathtt{DIVIDE\_ANY})$, and
        $b'.\text{Member}()$, then
        $\text{Times}(a, b') = \text{Times}(b', a) = c$.
*   `ReverseWeight`: the type of the corresponding reverse weight. Typically the
    same type as `Weight` for a (both left and right) semiring. For the left
    string semiring, it is the right string semiring.
*   `Reverse()`: a mapping from `Weight` to `ReverseWeight` s.t. for all
    $a, b$:

    *   $\text{Reverse}(\text{Reverse}(a)) = a$.
    *   $\text{Reverse}(\text{Plus}(a, b)) =$
        $\text{Plus}(\text{Reverse}(a), \text{Reverse}(b))$.
    *   $\text{Reverse}(\text{Times}(a, b)) =$
        $\text{Times}(\text{Reverse}(b), \text{Reverse}(a))$.

    Typically the identity mapping in a (both left and right) semiring. In the
    left string semiring, it maps to the reverse string in the right string
    semiring.
*   `Properties()` bitmask flags:

    *   `kLeftSemiring`: indicates weights form a left semiring: for all
        $a, b, c$, $\text{Times}(c, \text{Plus}(a, b)) =$
        $\text{Plus}(\text{Times}(c, a), \text{Times}(c, b))$.
    *   `kRightSemiring`: indicates weights form a right semiring: for all
        $a, b, c$, $\text{Times}(\text{Plus}(a, b), c) =$
        $\text{Plus}(\text{Times}(a, c), \text{Times}(b, c))$.
    *   `kCommutative`: for all $a, b$,
        $\text{Times}(a, b) = \text{Times}(b, a)$.
    *   `kIdempotent`: for all $a$, $\text{Plus}(a, a) = a$.
    *   `kPath`: for all $a, b$, $\text{Plus}(a, b) = a$ or
        $\text{Plus}(a, b) = b$.

`WeightTester` in `test/weight-tester.h` exercises this contract (except
`Quantize()`).

## Algebraic capability levels

Every level below assumes the
[baseline container and I/O requirements](#baseline-container-and-io-requirements).
Exact requirements for each algorithm live on its documentation page and header
in `lib/*.h`; the summary below groups operations by algebraic capability.

Level                                                | Key ops / flags                    | Examples
---------------------------------------------------- | ---------------------------------- | --------
[Structural](#structural-bipointed-set)              | `Zero()`, `One()`, equality        | `Concat`, `Union`
[Additive monoid](#additive-monoid)                  | `Plus`                             | `Condense`
[Monoid with zero](#multiplicative-monoid-with-zero) | `Times` (opt. `kCommutative`)      | `Compose`
[Opposite / dual](#opposite-dual-structure)          | `ReverseWeight`, `Reverse()`       | `Reverse`, `Push`
[Left/right semiring](#left-or-right-semiring)       | `kLeftSemiring` / `kRightSemiring` | `ShortestDistance`
[Weakly divisible](#weakly-divisible-semiring)       | `Divide`                           | `Reweight`
[Idempotent](#idempotent-semiring)                   | `kIdempotent`                      | `Minimize`
[Path](#path-semiring)                               | `kPath`, `NaturalLess`             | `Prune`

### Structural (bipointed set)

Requires only the baseline container and I/O requirements: a set $W$ with
distinguished elements `Zero()` and `One()`, forming a bipointed set
$(W, 0, 1)$.

Algorithms at this level: [ArcSort](arc_sort.md), [Closure](closure.md),
`ComplementFst`, [Concat](concat.md), [Connect](connect.md), [Equal](equal.md)
with a custom `WeightEqual` comparator, [Invert](invert.md),
[Project](project.md), [RandGen](rand_gen.md) with `UniformArcSelector` and
`weighted` set to `false`, [Relabel](relabel.md), [Replace](replace.md),
[Synchronize](synchronize.md), [TopSort](top_sort.md), [Union](union.md),
[Verify](verify.md), `ArcUniqueMapper`, `IdentityArcMapper`,
`IdentityStateMapper`, `InputEpsilonMapper`, `OutputEpsilonMapper`,
`RmWeightMapper`, `SuperFinalMapper`, and [Encode](encode_decode.md) /
`DecodeFst` without `kEncodeWeights`.

### Additive monoid

Requires `Plus` (associative, commutative, with identity `Zero()`).

Used by `Condense`, `ArcSumMapper`, and `PlusMapper`.

### Multiplicative monoid with zero

Requires `Times` (associative, with identity `One()` and annihilator `Zero()`),
plus `kCommutative` when combining two weighted FSTs.

Used by `TimesMapper`, `PowerMapper`, `PushLabelsComposeFilter`,
[Difference](difference.md) (the second input is unweighted, so `kCommutative`
is not required), [Compose](compose.md), and [Intersect](intersect.md).
`Compose` and `Intersect` do not require `kCommutative` when at least one input
is unweighted; see
[Non-commutative composition and `Disambiguate`](#non-commutative-composition-and-disambiguate)
for non-commutative weighted composition.

### Opposite (dual) structure

Requires `ReverseWeight` and `Reverse()` (an involution reversing `Times` order
and preserving `Plus`).

Used by [Reverse](reverse.md) (which also calls `Times` on `ReverseWeight` when
`require_superinitial` is `false` and no superinitial state is created, folding
the input's final weight into the reversed start state's outgoing arcs),
`ReverseWeightMapper`, and every operation that reverses the FST internally:
[ShortestDistance](shortest_distance.md) with `reverse` set to `true`,
[Push](push.md) with `REWEIGHT_TO_INITIAL`, [Prune](prune.md) when
`PruneOptions::distance` is `nullptr`, [Equivalent](equivalent.md) on weighted
acceptors, [Minimize](minimize.md) on cyclic, non-deterministic, or weighted
inputs and all transducers, [Determinize](determinize.md),
[Disambiguate](disambiguate.md), and [RmEpsilon](rm_epsilon.md) with pruning
thresholds, [RandEquivalent](rand_equivalent.md) when `kRightSemiring` is not
set, and [ShortestPath](shortest_path.md) with `nshortest > 1`.

### Left or right semiring

Requires `Plus`, `Times`, and `kLeftSemiring` (left-distributive) or
`kRightSemiring` (right-distributive). Operations that run `ShortestDistance` on
cyclic inputs also require $k$-closure on cycles.

*   [ShortestDistance](shortest_distance.md): `kRightSemiring` when `reverse` is
    `false`, `kLeftSemiring` when `reverse` is `true`, plus $k$-closed on
    cycles and `ApproxEqual`.
*   [RmEpsilon](rm_epsilon.md): `kRightSemiring`, $k$-closed on epsilon
    cycles, and `ApproxEqual`.
*   [EpsNormalize](eps_normalize.md): same as `RmEpsilon`, plus `GallicWeight`
    and `FactorWeightFst`.
*   [RandEquivalent](rand_equivalent.md): `kRightSemiring` or `kLeftSemiring`,
    `ApproxEqual`, and $k$-closed on cycles when `kIdempotent` is set.
    `kCommutative` is not required when `RandGenOptions::weighted` is `false`
    (even if both inputs are weighted); it is required when
    `RandGenOptions::weighted` is `true` and `RandGen` produces weighted paths.
*   `RmFinalEpsilon` and destructive [Decode](encode_decode.md): require
    `Times`, and additionally `Plus` when `kLeftSemiring` is set to merge
    multiple final-epsilon arcs; see
    [Destructive `Decode` versus delayed `DecodeFst`](#destructive-decode-versus-delayed-decodefst).

### Weakly divisible semiring

Requires `kLeftSemiring` with `Divide(..., DIVIDE_LEFT)` or `kRightSemiring`
with `Divide(..., DIVIDE_RIGHT)`, or 2-argument `Divide(a, b)` (defaulting
`DivideType` to `DIVIDE_ANY`) where noted.

*   [Reweight](reweight.md) and [Push](push.md): `kLeftSemiring` and
    `Divide(..., DIVIDE_LEFT)` for `REWEIGHT_TO_INITIAL`; `kRightSemiring` and
    `Divide(..., DIVIDE_RIGHT)` for `REWEIGHT_TO_FINAL` (`Push` also runs
    `ShortestDistance`).
*   `RemoveWeight`: `Divide(..., DIVIDE_LEFT)` when `at_final` is `false`;
    `Divide(..., DIVIDE_RIGHT)` when `at_final` is `true`.
*   [Equivalent](equivalent.md) on weighted acceptors and
    [Minimize](minimize.md) on weighted acceptors or any transducer:
    `kLeftSemiring` and `Divide(..., DIVIDE_LEFT)` (via `Push` with
    `REWEIGHT_TO_INITIAL`).
*   [Determinize](determinize.md): `kLeftSemiring`, `Divide(..., DIVIDE_LEFT)`,
    [zero-sum-free](glossary.md#zero-sum-free), `Member()`, `Quantize()`, and
    `Hash()`.
*   [Disambiguate](disambiguate.md): same as `Determinize`, plus `kCommutative`
    on weighted inputs.
*   [ShortestPath](shortest_path.md) with `unique` set to `true`:
    `DeterminizeFst` requirements on `ReverseWeight`.
*   `InvertWeightMapper`: 2-argument `Divide(a, b)` (defaulting `DivideType` to
    `DIVIDE_ANY`).
*   `PushWeightsComposeFilter`: 2-argument `Divide(a, b)` (defaulting
    `DivideType` to `DIVIDE_ANY`), `Times`, `Quantize()`, and `Hash()`.

### Idempotent semiring

Requires `kIdempotent` ($\text{Plus}(a, a) = a$, so
`IsIdempotent<Weight>::value` is `true`).

*   [Minimize](minimize.md) with `allow_nondet` set to `true` on
    non-deterministic FSTs.
*   [Isomorphic](isomorphic.md) (uses `NaturalLess` when `kIdempotent` is set;
    see
    [`Isomorphic` compile-time `IsIdempotent` branch](#isomorphic-compile-time-isidempotent-branch)).
*   [RandEquivalent](rand_equivalent.md) (skips cyclic composed FSTs when
    `kIdempotent` is not set).

### Path semiring

Requires `kPath` ($\text{Plus}(a, b) = a$ or $\text{Plus}(a, b) = b$;
implies `kIdempotent`, so `IsPath<Weight>::value` is `true`) and `NaturalLess`
(defined via `Plus`, `operator==`, and `operator!=`). Cyclic pruning and
shortest-path operations also require bounded cycle weights
($1 \oplus w = 1$).

*   [Prune](prune.md): `kPath`, bounded cycles, `NaturalLess`, and
    `ApproxEqual`, plus `kLeftSemiring` and `Reverse()` when
    `PruneOptions::distance` is `nullptr` (both `kLeftSemiring` and
    `kRightSemiring` are required mathematically for monotonicity of `Times`
    w.r.t. `NaturalLess`).
*   [ShortestPath](shortest_path.md): `kPath`, `kRightSemiring`, and bounded
    cycles for `nshortest == 1`, plus `kSemiring`
    (`kLeftSemiring | kRightSemiring`) for `nshortest > 1`.
*   [ShortestDistance](shortest_distance.md) with
    `ShortestDistanceOptions::first_path` set to `true`.
*   [Determinize](determinize.md), [Disambiguate](disambiguate.md), and
    [RmEpsilon](rm_epsilon.md) when weight or state pruning is enabled.
*   [Determinize](determinize.md) with `DETERMINIZE_DISAMBIGUATE`.

## Comparison, hashing, and conversion helpers

Several non-algebraic helpers are required independently of the semiring level:

*   `ApproxEqual`: used by [Equal](equal.md) (default `WeightApproxEqual`),
    [Isomorphic](isomorphic.md), [ShortestDistance](shortest_distance.md),
    [RmEpsilon](rm_epsilon.md), [EpsNormalize](eps_normalize.md),
    [Prune](prune.md), [Push](push.md), weighted [Equivalent](equivalent.md),
    weighted and transducer [Minimize](minimize.md),
    [Determinize](determinize.md) and [Disambiguate](disambiguate.md) with
    pruning thresholds, [RandEquivalent](rand_equivalent.md), and
    [ShortestPath](shortest_path.md) (`nshortest > 1`).
*   `Quantize()`: used by `QuantizeMapper`, [Determinize](determinize.md),
    [Disambiguate](disambiguate.md), `FactorWeightFst` (and thus
    [EpsNormalize](eps_normalize.md), transducer
    [Determinize](determinize.md)/[Disambiguate](disambiguate.md)/[Minimize](minimize.md),
    and [Push](push.md) with `kPushLabels`), [Equivalent](equivalent.md) on
    weighted acceptors, [Minimize](minimize.md) on weighted acceptors and all
    transducers, `PushWeightsComposeFilter`, [ShortestPath](shortest_path.md)
    with `unique` set to `true` (on `ReverseWeight`), and
    [Isomorphic](isomorphic.md) when `kIdempotent` is not set.
*   `Hash()`: used by [Encode](encode_decode.md) / `EncodeMapper` (when
    `kEncodeWeights` is set, including weighted [Equivalent](equivalent.md) and
    weighted/transducer [Minimize](minimize.md); instantiated at compile time
    regardless), [Determinize](determinize.md), [Disambiguate](disambiguate.md),
    `FactorWeightFst` (and thus [EpsNormalize](eps_normalize.md), transducer
    [Determinize](determinize.md)/[Disambiguate](disambiguate.md)/[Minimize](minimize.md),
    and [Push](push.md) with `kPushLabels`), `PushWeightsComposeFilter` (via
    `WeightFilterState`), `AcyclicMinimizer` in [Minimize](minimize.md) (for
    deterministic acyclic acceptors), [ShortestPath](shortest_path.md) with
    `unique` set to `true` (on `ReverseWeight`), and [Isomorphic](isomorphic.md)
    when `kIdempotent` is not set.
*   `WeightConvert<FromWeight, ToWeight>`: used by `WeightConvertMapper`,
    [RandGen](rand_gen.md), and [RandEquivalent](rand_equivalent.md).
    `LogProbArcSelector` requires `WeightConvert<FromWeight, Log64Weight>`;
    `FastLogProbArcSelector` requires both
    `WeightConvert<FromWeight, Log64Weight>` and
    `WeightConvert<Log64Weight, FromWeight>` (even when `weighted` is `false`);
    and setting `weighted` to `true` (the default in `RandGenFstOptions`, versus
    `false` in `RandGenOptions`) requires a
    `WeightConvert<Log64Weight, ToWeight>` specialization.

## Implementation notes for custom weights

### Compile-time instantiation versus runtime branches

Because C++ instantiates all runtime branches even when a call's options or
input FST properties only take one of them (such as `reverse = false`,
`nshortest = 1`, or an unweighted acceptor), untaken branches can pull in
heavier internal helpers (`Reverse`, `Prune`, `GallicWeight`, `FactorWeightFst`,
`DeterminizeFst`). A custom weight must either satisfy those branches or call a
narrower overload:

*   `Weight::Properties()` must be `static constexpr` because
    `IsIdempotent<Weight>`, `IsPath<Weight>`, and `static_assert` checks
    evaluate it at compile time.
*   When `kSemiring` is set, [ShortestPath](shortest_path.md) instantiates
    `internal::NShortestPath`, `Reverse`, `ShortestDistance`, and
    `DeterminizeFst<ReverseArc<Arc>>` (requiring `Weight::ReverseWeight` to be
    the same type as `Weight`, since it passes `std::vector<Weight>*` to
    `DeterminizeFst<ReverseArc<Arc>>`) even when `nshortest` is `1` and `unique`
    is `false`. Right-only path semirings (without `kLeftSemiring`) skip the
    `nshortest > 1` branch via `if constexpr` and compile for `nshortest == 1`
    without `Reverse()`, `Divide`, `Quantize()`, or `Hash()`.
*   The simplified 4-argument `ShortestDistance(fst, &dist, false)` overload
    instantiates `ReverseArc<Arc>` and `Reverse()` at compile time even when
    `reverse` is `false`; the `ShortestDistanceOptions` overload and the scalar
    `ShortestDistance(fst)` overload (when `kRightSemiring` is set) compile
    without `Reverse()`.
*   [Prune](prune.md) instantiates reverse `ShortestDistance` (`Reverse()`,
    `Member()`, and `NoWeight()`) at compile time even when
    `PruneOptions::distance` is non-null.
*   Constructive `Push<Arc, rtype>(ifst, ofst, ptype, delta)` instantiates
    `GallicWeight`, `FactorWeightFst`, and `FromGallicMapper` at compile time
    even when `kPushLabels` is not set; only destructive `Push(fst, ...)` avoids
    them.
*   The 1- and 2-argument `DeterminizeFst` constructors,
    [Determinize](determinize.md), and [Disambiguate](disambiguate.md)
    instantiate the transducer `GallicWeight` / `FactorWeightFst` /
    `FromGallicMapper` path at compile time even for acceptors (only the
    4-argument acceptor-only `DeterminizeFst(fst, in_dist, out_dist, opts)`
    constructor avoids it).
*   For `kPath` weights, destructive [RmEpsilon](rm_epsilon.md),
    [Determinize](determinize.md), and [Disambiguate](disambiguate.md)
    instantiate `Prune` (and for `Determinize` and `Disambiguate`, reverse
    `ShortestDistance`) at compile time even when thresholds are unset.
*   [Equivalent](equivalent.md) and [Minimize](minimize.md) check acceptor,
    weighted, acyclic, and `sfst` conditions at runtime, so all branches
    (`Push`, `QuantizeMapper`, `EncodeMapper`, and for `Minimize`, `Decode`,
    `AcyclicMinimizer`, `CyclicMinimizer`, `GallicWeight`, `FactorWeightFst`,
    and `GallicToNewSymbolsMapper`) are instantiated at compile time.
*   [Reverse](reverse.md) instantiates `Times` on `ReverseWeight` even when
    `require_superinitial` is `true`, and `EncodeMapper` instantiates `Zero()`,
    `operator!=`, `Hash()`, and `NoWeight()` regardless of flags.

### Transducer lifting into `GallicWeight`

Any algorithm or mapper touching `GallicWeight` (`ToGallicMapper`,
`FromGallicMapper`, `GallicToNewSymbolsMapper`,
[EpsNormalize](eps_normalize.md), [Push](push.md) with `kPushLabels`, and
[Determinize](determinize.md), [Disambiguate](disambiguate.md), and
[Minimize](minimize.md)) requires `Weight::ReverseWeight` at compile time
because `GallicWeight` declares its own `ReverseWeight` alias unconditionally.
`FromGallicMapper` also instantiates `operator<<` for error logging, and
`GallicWeight<..., GALLIC>` uses `NoWeight()` via `UnionWeight`. Even without
`kPushWeights`, `Push` with `kPushLabels` still runs `ShortestDistance` and
`Reweight` over `GallicWeight` and factors with `FactorWeightFst`.

### `Isomorphic` compile-time `IsIdempotent` branch

[Isomorphic](isomorphic.md) selects its arc-comparison strategy at compile time
using `IsIdempotent<Weight>`. When `kIdempotent` is set, it sorts arcs with
`NaturalLess` (avoiding `Quantize()` and `Hash()`); this requires `NaturalLess`
to be a strict weak ordering, which is guaranteed by `kPath` but not by
`kIdempotent` alone. When `kIdempotent` is not set, it sorts by
`Quantize(delta).Hash()` and detects hash collisions with `operator!=` (raising
an error if unequal quantized weights hash to the same value).

### Destructive `Decode` versus delayed `DecodeFst`

Destructive [Decode](encode_decode.md) calls `RmFinalEpsilon`, which requires
`Times`, and additionally `Plus` when `kLeftSemiring` is set (merging multiple
final-epsilon arcs into a state's final weight; without `kLeftSemiring`, at most
one final-epsilon arc is folded into a non-final state). Delayed `DecodeFst`
does not call `RmFinalEpsilon`.

### Non-commutative composition and `Disambiguate`

Setting `ComposeFstImplOptions::allow_noncommute` to `true` permits composing
two weighted non-commutative FSTs only via delayed `ComposeFst`; neither
`Compose`, `ComposeFstOptions`, [Intersect](intersect.md), nor `IntersectFst`
exposes `allow_noncommute`. Similarly, [Disambiguate](disambiguate.md)
internally composes the input with itself via `ComposeFstOptions` without
stripping weights, so weighted non-commutative inputs currently fail with an
error.
