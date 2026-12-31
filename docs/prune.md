# Prune

## Description

This operation deletes states and arcs in the input FST that do not belong to a
successful path whose weight is no more (w.r.t. the natural semiring order) than
the weight of the shortest path in the input FST ⊗-times the threshold *t* (or
*t* ⊗-times the shortest path weight when `PruneOptions::threshold_initial` is
`true`).

Weights must have the [path property](weight_requirements.md) and be left and
right distributive (commutativity is not required), and cycle weights must be
bounded ($1 \oplus w = 1$). Both destructive and constructive implementations
are available.

## Usage

```cpp
template <class Arc>
void Prune(MutableFst<Arc> *fst, typename Arc::Weight threshold);
```

```cpp
template <class Arc>
void Prune(const Fst<Arc> &ifst, MutableFst<Arc> *ofst, typename Arc::Weight threshold);
```

```bash
fstprune [--opts] in.fst out.fst
    --weight: type = string, default = ""
      Weight parameter
```

### A:

![Input FST A for Prune operation.](images/prune1.jpg)

### Prune of A with threshold 3:

![Result of Prune(A) with a given threshold.](images/prune2.jpg)

```bash
Prune(&A, 3);
Prune(A, &B, 3);
fstprune --weight=3 a.fst out.fst
```

## Complexity

`Prune:`

*   Time: $O(V \log V + E)$
*   Space: $O(V + E)$

where $V$ = # of states and $E$ = # of arcs.
