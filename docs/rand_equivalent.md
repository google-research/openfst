# RandEquivalent

## Description

This operation tests if two FSTs are equivalent by randomly generating *N*
paths, choosing randomly between the two FSTs.

For each randomly generated path, the algorithm computes for each of the two
FSTs the sum of the weights of all the successful paths sharing the same input
and output labels as the considered randomly generated path and checks that
these two values are within 'delta'.

The random generation can be specified in the same way as for the
[RandGen](rand_gen.md) operation.

Internally, `RandEquivalent` uses [RandGen](rand_gen.md), [Compose](compose.md),
[ShortestDistance](shortest_distance.md), and `operator<<` (for `VLOG`
diagnostics). It requires `kRightSemiring` or `kLeftSemiring`, `Plus`, `Times`,
`ApproxEqual`, `Member()`, and `NoWeight()`, plus `Reverse()` when
`kRightSemiring` is not set. When `RandGenOptions::weighted` is `false` (the
default), `Compose` only composes each input with unweighted projected paths, so
`kCommutative` is not required even when both inputs are weighted;
`kCommutative` is required when `RandGenOptions::weighted` is `true` and
`RandGen` produces weighted paths. When `kIdempotent` is set, cyclic composed
FSTs are evaluated rather than skipped, so weights must be $k$-closed on
cycles; when `kIdempotent` is not set, cyclic composed FSTs are skipped.
Selector and weighted-output `WeightConvert` requirements match
[RandGen](rand_gen.md). See [FST Weight Requirements](weight_requirements.md).

## Usage

```cpp
template <class Arc>
bool RandEquivalent(const Fst<Arc> &fst1, const Fst<Arc> &fst2,
                    int32_t npath, absl::BitGenRef bit_gen,
                    float delta = kDelta,
                    int32_t max_length = std::numeric_limits<int32_t>::max(),
                    bool *error = nullptr);
```

```cpp
template <class Arc, class ArcSelector>
bool RandEquivalent(const Fst<Arc> &fst1, const Fst<Arc> &fst2,
                    int32_t npath, const RandGenOptions<ArcSelector> &opts,
                    absl::BitGenRef bit_gen, float delta = kDelta,
                    bool *error = nullptr);
```

```bash
fstequivalent --random [-npath=$n] [--delta=$delta] [--seed=$seed] [--max_length=$max_length] in1.fst in2.fst
```

## Example

**`A`**                          | **`B`**
-------------------------------- | -------
![FST A.](images/randequiv1.png) | ![FST B (stochastically equivalent to A).](images/randequiv2.png)

```bash
RandEquivalent(A, B, npaths, RandGenOptions<ArcSelector>(selector), bit_gen, kDelta);

fstequivalent --random --npath=$npaths a.fst b.fst
```

**`ArcSelector`**    | **`npaths`** | **`RandEquivalent(A, B)`**
-------------------- | ------------ | --------------------------
`UniformArcSelector` | `10`         | `false`
`LogProbArcSelector` | `10`         | `true`
`LogProbArcSelector` | `1000000`    | `false`

## See Also

[Equal](equal.md), [Equivalent](equivalent.md), [Isomorphic](isomorphic.md)
