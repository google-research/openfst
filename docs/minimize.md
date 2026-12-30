# Minimize

## Description

This operation performs the minimization of deterministic weighted automata and
transducers (and non-deterministic FSTs when `allow_nondet` is `true` and the
semiring is idempotent).

If the input FST `A` is an automaton (acceptor), this operation produces the
minimal automaton `B` equivalent to `A`, i.e. the automaton with a minimal
number of states that is equivalent to `A`.

If the input FST `A` is a transducer, this operation internally builds an
equivalent transducer with a minimal number of states. However, this minimality
is obtained by allowing transitions having strings of symbols as output labels,
known in the literature as a *real-time* transducer. Such transducers are not
directly supported by the library. By default, `Minimize` will convert such a
transducer by expanding each string-labeled transition into a sequence of
transitions. This will result in the creation of new states, hence losing the
minimality property. If a second output argument is given to `Minimize`, then
the first output `B` will be the minimal real-time transducer with each string
that is the output label of a transition being mapped to a new output symbol,
and the second output transducer `C` represents the mapping between new output
labels and old output labels. Hence, we will have that `A` is equivalent to
`B ∘ C`.

### Weight requirements

Deterministic acyclic unweighted acceptors use `AcyclicMinimizer` (`Zero()`,
`One()`, `Hash()`, `operator==`, and `operator!=`); cyclic or non-deterministic
unweighted acceptors use `CyclicMinimizer` (`Zero()`, `One()`, `Reverse()`,
`operator==`, and `operator!=`, without `Hash()`).

All transducers and weighted acceptors run [Push](push.md) with
`REWEIGHT_TO_INITIAL`, `QuantizeMapper`, [Encode](encode_decode.md), and
[Decode](encode_decode.md), requiring a weakly left-divisible
[left semiring](weight_requirements.md) (`kLeftSemiring`) that is $k$-closed
on cycles, along with `Plus`, `Times`, `Divide(..., DIVIDE_LEFT)`, `Reverse()`,
`ApproxEqual`, `Quantize()`, `Hash()`, `Member()`, and `NoWeight()`. Transducers
also lift weights into `GallicWeight` and either factor them with
`FactorWeightFst` (when `sfst` is `nullptr`, using `FromGallicMapper` and
`operator<<`) or map them with `GallicToNewSymbolsMapper` (when `sfst` is
non-null). Minimizing non-deterministic FSTs (`allow_nondet` set to `true`)
additionally requires `kIdempotent`.

Because the acceptor, weighted, acyclic, and `sfst` checks occur at runtime, all
of these paths are instantiated at compile time.

## Usage

```cpp
template <class Arc>
void Minimize(MutableFst<Arc> *fst, MutableFst<Arc> *sfst = nullptr,
              float delta = kShortestDelta, bool allow_nondet = false);
```

```bash
fstminimize  in.fst [out1.fst [out2.fst]]
```

## Examples

### Acceptor minimization

**`A`**                                                      | **`B`**
------------------------------------------------------------ | -------
![Input automaton A for Minimization.](images/minimize1.png) | ![Result of Minimize(A) for an automaton.](images/minimize2.png)

```bash
Minimize(&A);
fstminimize a.fst b.fst
```

### Transducer minimization

**`A`**                                                         | **`B`**
--------------------------------------------------------------- | -------
![Input transducer A for Minimization.](images/t-minimize1.png) | ![Result of Minimize(A) for a transducer (deterministic).](images/t-minimize2.png)

```bash
Minimize(&A);
fstminimize a.fst b.fst
```

**`A`**                                                         | **`B`**                                                                                             | **`C`**
--------------------------------------------------------------- | --------------------------------------------------------------------------------------------------- | -------
![Input transducer A for Minimization.](images/t-minimize1.png) | ![Result of Minimize(A) using the second output argument (state-weighted).](images/t-minimize3.png) | ![Result of Minimize(A) using the second output argument (minimized transducer).](images/t-minimize4.png)

```bash
Minimize(&A, &C);
fstminimize a.fst b.fst c.fst
```

## Complexity

`Minimize`

*   Time:

*   Acyclic: $O(E)$

*   Unweighted: $O(E \log V)$

*   Weighted: complexity of [shortest distance](shortest_distance.md) +
    complexity of unweighted minimization

where $V$ = # of states and $E$ = # of transitions in the input Fst.

## References

*   John E. Hopcroft. An n log n algorithm for minimizing the states in a finite
    automaton. In Z. Kohavi, editor, The Theory of Machines and Computations,
    pages 189-196. Academic Press, 1971.
*   Mehryar Mohri.
    [Minimization algorithms for sequential transducers](http://www.cs.nyu.edu/~mohri/postscript/tcs.ps).
    *Theoretical Computer Science*, 234(1-2): 177-201, 2000.
*   Dominique Revuz. Minimisation of Acyclic Deterministic Automata in Linear
    Time. *Theoretical Computer Science*, 92(1): 181-189, 1992.
