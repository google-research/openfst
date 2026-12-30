# RmEpsilon

## Description

This operation removes [epsilon](glossary.md#epsilon)-transitions (when both the
input and output label are an epsilon) from a transducer. The result will be an
[equivalent](glossary.md#equivalent) FST that has no such epsilon transitions.

The weights must form a [right semiring](weight_requirements.md)
(`kRightSemiring`) that is $k$-closed on epsilon cycles, and support `Plus`,
`Times`, `ApproxEqual`, and `Member()`. An acyclic FST with `TopOrderQueue` (or
`AutoQueue`, which selects it) does not require $k$-closure; delayed
`RmEpsilonFst` uses `FifoQueue`, and `AutoQueue` also uses `NaturalLess` on
cyclic inputs with `kPath`. Enabling weight or state pruning
(`RmEpsilonOptions::weight_threshold` or `RmEpsilonOptions::state_threshold`)
additionally requires `kPath`, bounded cycle weights ($1 \oplus w = 1$),
`kLeftSemiring`, `NaturalLess`, `Reverse()`, and `NoWeight()` (via
[Prune](prune.md)). For `kPath` weights, destructive `RmEpsilon` instantiates
`Prune` at compile time even when neither threshold is set.

## Usage

```cpp
template <class Arc>
void RmEpsilon(MutableFst<Arc> *fst);
```

```cpp
template <class Arc> RmEpsilonFst<Arc>::
RmEpsilonFst(const Fst<Arc>& fst);
```

[`RmEpsilonFst`](https://www.openfst.org/doxygen/fst/html/classfst_1_1RmEpsilonFst.html)

```bash
fstrmepsilon [--opts] a.fst out.fst
 --connect: Trim output (def: true)
```

## Examples

### A:

![Input FST with epsilon transitions.](images/rmepsilon1.jpg)

(TropicalWeight)

### RmEpsilon of A:

![Result of RmEpsilon(A).](images/rmepsilon2.jpg)

```bash
RmEpsilon(&A);
RmEpsilonFst<Arc>(A);
fstrmepsilon a.fst out.fst
```

## Complexity

`RmEpsilon:`

*   Time:

*   Unweighted: $O(V^2 + V E)$

*   Acyclic: $O(V^2 + V E)$

*   Tropical semiring: $O(V^2 \log V + V E)$

*   General: *exponential*

*   Space: $O(V E)$

where $V$ = # of states and $E$ = # of arcs.

`RmEpsilonFst:`

*   Time:

*   Unweighted: $O(v^2 + v e)$

*   General: *exponential*

*   Space: $O(v e)$

where $v$ = # of states visited, $e$ = # of arcs visited. Constant time to
visit an input state or arc is assumed and exclusive of
[caching](advanced_usage.md#caching).

## Caveats

See [here](efficiency.md#algorithm-specific-issues) for a discussion on
efficient usage.

## References

*   Mehryar Mohri.
    [Generic Epsilon-Removal and Input Epsilon-Normalization Algorithms for Weighted Transducers](http://www.cs.nyu.edu/~mohri/postscript/ijfcs.ps),
    *International Journal of Computer Science*, 13(1):129-143 (2002).
