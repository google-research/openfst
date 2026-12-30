# ShortestPath

## Description

This operation produces an FST containing the $n$-shortest paths in the input
FST. The $n$-shortest paths are the $n$-lowest weight paths w.r.t. the
natural semiring order. The single path that can be read from the $i$-th of at
most $n$ transitions leaving the initial state of the resulting FST is the
$i$-th shortest path.

### Weight requirements

For `nshortest` equal to `1`, the algorithm requires a right-distributive
[path semiring](weight_requirements.md) (`kRightSemiring` and `kPath`, e.g.,
`TropicalWeight`) with bounded cycle weights ($1 \oplus w = 1$), using `Plus`,
`Times`, `Zero()`, `One()`, `operator==`, `operator!=`, and `Member()` (plus
`NaturalLess` when using `AutoQueue` or `NaturalShortestFirstQueue`).

For `nshortest > 1`, it additionally requires `kSemiring`
(`kLeftSemiring | kRightSemiring`), `Reverse()`, `NaturalLess`, `ApproxEqual`,
and `NoWeight()`. Setting `ShortestPathOptions::unique` to `true` with
`nshortest > 1` invokes `DeterminizeFst` on the reversed FST
(`ReverseArc<Arc>`), additionally requiring `Divide(..., DIVIDE_LEFT)`,
`Quantize()`, `Hash()`, and [zero-sum-free](glossary.md#zero-sum-free) weights
on `ReverseWeight` (corresponding to `DIVIDE_RIGHT` on `Weight`).

The `nshortest > 1` branch is guarded at compile time by
`(Weight::Properties() & kSemiring) == kSemiring`: right-only path semirings
compile for `nshortest == 1` without instantiating `internal::NShortestPath`,
`Reverse`, `ShortestDistance`, or `DeterminizeFst<ReverseArc<Arc>>` (and report
`kError` if called with `nshortest > 1`). When `kSemiring` is set, those
branches (including the `unique` requirement that `Weight::ReverseWeight` be the
same type as `Weight`) are still instantiated at compile time even when
`nshortest` is `1` and `unique` is `false`.

## Usage

```cpp
template <class Arc>
void ShortestPath(const Fst<Arc> &ifst, MutableFst<Arc> *ofst,
                  int32_t nshortest = 1, bool unique = false,
                  bool first_path = false,
                  typename Arc::Weight weight_threshold = Arc::Weight::Zero(),
                  typename Arc::StateId state_threshold = kNoStateId,
                  float delta = kShortestDelta);
```

```bash
fstshortestpath [--opts] a.fst out.fst
    --nshortest: type = int64, default = 1
      Return N-shortest paths
    --unique: default = false
      Return only distinct strings (NB: must be acceptor; epsilons treated as regular symbols)
```

## Examples

### A:

![Input FST A.](images/shortestpath1.jpg)

(TropicalWeight)

### Shortest path in A:

![Result of ShortestPath(A) (1-shortest).](images/shortestpath2.jpg)

### 2-shortest paths in A:

![Result of ShortestPath(A, 2) (2-shortest).](images/shortestpath3.jpg)

## Complexity

`ShortestPath:`

*   **1-shortest path:**

*   Time: $O(V \log V + E)$

*   Space: $O(V)$

*   **n-shortest paths:**

*   Time: $O(V \log V + n V + n E)$

*   Space: $O(n V)$

where $V$ = # of states and $E$ = # of arcs. See
[here](efficiency.md#algorithm-specific-issues) for more discussion on
efficiency.

## Caveats

See [here](efficiency.md#algorithm-specific-issues) for a discussion on
efficient usage.

## See Also

[ShortestDistance](shortest_distance.md),
[State Queues](advanced_usage.md#state-queues)

## References

*   Mehryar Mohri.
    [Semiring Framework and Algorithms for Shortest-Distance Problems](http://www.cs.nyu.edu/~mohri/postscript/jalc.ps),
    *Journal of Automata, Languages and Combinatorics*, 7(3):321-350, 2002.
*   Mehryar Mohri and Michael Riley.
    [An Efficient Algorithm for the n-best-strings problem](http://www.cs.nyu.edu/~mohri/postscript/nbest.ps),
    In *Proceedings of the International Conference on Spoken Language
    Processing 2002 (ICSLP '02)*.
