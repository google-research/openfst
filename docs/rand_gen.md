# RandGen

## Description

This operation randomly generates a set of successful paths in the input FST.
The operation relies on an `ArcSelector` object for randomly selecting an
outgoing transition at a given state in the input FST. The default arc selector,
`UniformArcSelector`, randomly selects a transition using the uniform
distribution. `LogProbArcSelector` randomly selects a transition w.r.t. the
weights treated as negative log probabilities after normalizing for the total
weight leaving the state. In all cases, finality is treated as a transition to a
super-final state.

[Weight requirements](weight_requirements.md) depend on the selector and the
`weighted` option (`RandGenOptions::weighted` defaults to `false`;
`RandGenFstOptions::weighted` defaults to `true`), where `FromWeight` and
`ToWeight` are the input and output arc weights:

*   `UniformArcSelector` with `weighted` set to `false`: structural only
    (`Zero()`, `One()`, `operator==`, and `operator!=`).
*   `LogProbArcSelector`: `WeightConvert<FromWeight, Log64Weight>`.
*   `FastLogProbArcSelector`: both `WeightConvert<FromWeight, Log64Weight>` and
    `WeightConvert<Log64Weight, FromWeight>`, plus `operator==` (even when
    `weighted` is `false`).
*   `weighted` set to `true`: a `WeightConvert<Log64Weight, ToWeight>`
    specialization.

## Usage

```cpp
template <class FromArc, class ToArc>
void RandGen(const Fst<FromArc> &ifst, MutableFst<ToArc> *ofst,
             absl::BitGenRef bit_gen);
```

```cpp
template <class FromArc, class ToArc, class Selector>
void RandGen(const Fst<FromArc> &ifst, MutableFst<ToArc> *ofst,
             const RandGenOptions<Selector> &opts, absl::BitGenRef bit_gen);
```

```cpp
template <class FromArc, class ToArc, class Sampler>
RandGenFst<FromArc, ToArc, Sampler>::RandGenFst(
    const Fst<FromArc> &fst, const RandGenFstOptions<Sampler> &opts,
    absl::BitGenRef bit_gen);
```

```bash
fstrandgen [--max_length=$l] [--npath=$n] [--seed=$s] [--select=$sel] in.fst out.fst
```

## Example

### A:

![Input FST for random generation.](images/randgen1.png)

### Random generation using UniformArcSelector:

![A randomly generated path from the FST.](images/randgen2.png)

```bash
RandGen(A, &B, bit_gen);
RandGen(A, &B, RandGenOptions<UniformArcSelector<Arc>>(UniformArcSelector<Arc>()), bit_gen);

fstrandgen a.fst b.fst
```

### Random generation using LogProbArcSelector:

![Another randomly generated path.](images/randgen3.png)

```bash
RandGen(A, &B, RandGenOptions<LogProbArcSelector<Arc>>(LogProbArcSelector<Arc>()), bit_gen);

fstrandgen --select=log_prob a.fst b.fst
```

## Complexity:

`RandGen`

*   Time: $O(N \cdot L \cdot cT)$
*   Space: $O(N \cdot L + cS)$

where $N$ = number of paths to be generated, $L$ = expected length of a
successful path according to the considered arc selector, $cT$ = time required
for randomly selecting an arc, and $cS$ = space required for randomly
selecting an arc.
