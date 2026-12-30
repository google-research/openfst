# Reverse

## Description

This operation reverses an FST. If `A` transduces string `x` to `y` with weight
`a`, then the reverse of `A` transduces the reverse of `x` to the reverse of `y`
with weight `a.Reverse()`.

Typically, `a` = `a.Reverse()` and `FromArc` = `ToArc` (e.g. for
`TropicalWeight` or `LogWeight`). In general, e.g., when the weights only form a
left or right semiring, the output arc type must match the input arc type except
having the [reversed Weight type](weight_requirements.md) (`ReverseWeight` and
`Reverse()`), together with `Zero()`, `One()`, `operator==`, and `operator!=`.
When `require_superinitial` is `false` and no superinitial state is created,
`Reverse` also calls `Times` on `ReverseWeight` to fold the input's final weight
into the reversed start state's outgoing arcs (`Times` on `ReverseWeight` is
instantiated at compile time even when `require_superinitial` is `true`).

## Usage

```cpp
template <class FromArc, class ToArc>
void Reverse(const Fst<FromArc> &ifst, MutableFst<ToArc> *ofst,
             bool require_superinitial = true);
```

```bash
fstreverse a.fst out.fst
```

## Examples

### A:

![Input FST A.](images/reverse1.jpg)

### Reverse of A:

![Result of Reverse(A).](images/reverse2.jpg)

```bash
Reverse(A, &B);
fstreverse a.fst out.fst
```

## Complexity

`Reverse`:

*   Time: $O(V + E)$
*   Space: $O(V + E)$

where $V$ = # of states and $E$ = # of arcs.
