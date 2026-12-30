# ShortestDistance

## Description

This operation computes the shortest distance from the initial state to every
state (when `reverse` is `false`) or from every state to the final states (when
`reverse` is `true`). The *shortest distance* from $p$ to $q$ is the
$\oplus$-sum of the weights of all the paths between $p$ and $q$.

### Weight requirements

Weights must form a [right semiring](weight_requirements.md) (`kRightSemiring`)
when `reverse` is `false`, or a [left semiring](weight_requirements.md)
(`kLeftSemiring`, also requiring `Reverse()`) when `reverse` is `true`, and must
be $k$-closed (i.e., $1 \oplus x \oplus x^2 \oplus \dots \oplus x^{k+1} = 1
\oplus x \oplus x^2 \oplus \dots \oplus x^k$, valid for non-negative
`TropicalWeight`) or $k$-closed when restricted to the automaton (valid for
`TropicalWeight` with no negative weight cycles). On acyclic FSTs with
`TopOrderQueue` (or `AutoQueue`, which selects it), $k$-closure is not
required.

`ShortestDistance` uses `Plus`, `Times`, `ApproxEqual`, `Member()`, and
`NoWeight()` (and `NaturalLess` when using `AutoQueue` or
`NaturalShortestFirstQueue` with `kPath`). Setting
`ShortestDistanceOptions::first_path` to `true` additionally requires `kPath`.

At compile time, the `ShortestDistanceOptions` overload and the scalar
`ShortestDistance(fst)` overload (when `kRightSemiring` is set) compile without
`Reverse()`; the simplified 4-argument overload still instantiates `Reverse()`
even when `reverse` is `false`.

## Usage

```cpp
template <class Arc>
void ShortestDistance(const Fst<Arc> &fst,
                      std::vector<typename Arc::Weight> *distance,
                      bool reverse = false, float delta = kShortestDelta);
```

```bash
fstshortestdistance [--opts] a.fst [distance.txt]
    --reverse: type = bool, default = false
      Perform in the reverse direction
```

## Examples

### A, over the tropical semiring:

![Illustration of shortest distance calculation.](images/shortestdistance.jpg)

(TropicalWeight)

### Shortest distance from the initial state

State | Distance
----- | --------
`0`   | `0`
`1`   | `3`
`2`   | `5`
`3`   | `7`

```bash
ShortestDistance(A, &distance);
fstshortestdistance a.fst
```

### Shortest distance to the final states

State | Distance
----- | --------
`0`   | `10`
`1`   | `7`
`2`   | `7`
`3`   | `3`

```bash
ShortestDistance(A, &distance, true);
fstshortestdistance --reverse A.fst
```

## Complexity

`ShortestDistance:`

*   Time:

*   Acyclic: $O(V + E)$

*   Cyclic:

*   Tropical semiring: $O(V \log V + E)$

*   General: exponential

*   Space: $O(V)$

where $V$ = # of states and $E$ = # of arcs.

## Caveats

See [here](efficiency.md#algorithm-specific-issues) for a discussion on
efficient usage.

## See Also

[ShortestPath](shortest_path.md), [State Queues](advanced_usage.md#state-queues)

## References

*   Mehryar Mohri.
    [Semiring Framework and Algorithms for Shortest-Distance Problems](http://www.cs.nyu.edu/~mohri/postscript/jalc.ps),
    *Journal of Automata, Languages and Combinatorics*, 7(3):321-350, 2002.
