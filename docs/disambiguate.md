# Disambiguate

## Description

This operation disambiguates a weighted transducer. The result will be an
[equivalent](glossary.md#equivalent) FST that has the property that no two
successful paths have the same input labeling. For this algorithm,
[epsilon](glossary.md#epsilon) transitions are treated as regular symbols (cf.
[RmEpsilon](rm_epsilon.md)).

The transducer must be [functional](glossary.md#functional).

### Weight requirements

Weights must form a weakly left-divisible
[left semiring](weight_requirements.md) (`kLeftSemiring`) and be
[zero-sum-free](glossary.md#zero-sum-free) (e.g., `TropicalWeight` and
`LogWeight`), using `Plus`, `Times`, `Divide(..., DIVIDE_LEFT)`, `Member()`,
`Quantize()`, `Hash()`, `Zero()`, `One()`, `operator==`, and `operator!=`. On
weighted inputs, `Disambiguate` internally composes the input with itself via
`ComposeFstOptions` without stripping weights, so `kCommutative` is currently
required for weighted inputs. Transducers lift weights into `GallicWeight` and
factor them with `FactorWeightFst` (requiring `Weight::ReverseWeight`,
`NoWeight()`, and `operator<<` via `FromGallicMapper`).

Setting `DisambiguateOptions::weight_threshold` or
`DisambiguateOptions::state_threshold` additionally requires `kPath`, bounded
cycle weights ($1 \oplus w = 1$), `NaturalLess`, `ApproxEqual`, `Reverse()`,
and `NoWeight()` (via [ShortestDistance](shortest_distance.md) and
[Prune](prune.md)).

At compile time, `Disambiguate` instantiates the transducer `GallicWeight` path
(via `DeterminizeFst`) even for acceptors, and for `kPath` weights instantiates
`ShortestDistance` and `Prune` even when thresholds are unset.

## Usage

```cpp
template <class Arc>
void Disambiguate(const Fst<Arc> &ifst, MutableFst<Arc> *ofst);
```

## Examples

### A:

![Input FST with ambiguous paths.](images/disamb1.jpg)

(TropicalWeight)

### Disambiguate of A:

![Result of Disambiguate(A).](images/disamb2.jpg)

```bash
Disambiguate(A, &out);
fstdisambiguate a.fst out.fst
```

### Determinize of A:

![Another disambiguation example.](images/disamb3.jpg)

(For comparison since [deterministic](glossary.md#deterministic) implies
[unambiguous](glossary.md#unambiguous).)

## Complexity

`Disambiguate`:

*   Disambiguate: *exponential (polynomial in the size of the output)*
*   Non-disambiguable: *does not terminate*

The disambiguable automata include all unweighted, all acyclic and all
determinizable input. There are disambiguable automata that are not
determinizable.

## See Also

[Determinize](determinize.md), [RmEpsilon](rm_epsilon.md)

## References

*   Mehryar Mohri and Michael Riley,
    [On the Disambiguation of Weighted Automata](http://arxiv.org/abs/1405.0500),
    *ArXiv e-prints*, cs-FL/1405.0500, 2014.
