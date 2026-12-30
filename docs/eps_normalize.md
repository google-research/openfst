# EpsNormalize

## Description

Returns an [equivalent](glossary.md#equivalent) FST that is epsilon-normalized.
An acceptor is epsilon-normalized if it is [epsilon-removed](rm_epsilon.md). A
transducer is input epsilon-normalized if additionally on each path any epsilon
input label follows all non-epsilon input labels. Output epsilon-normalized is
defined similarly.

The input FST needs to be [functional](glossary.md#functional). The weights must
form a [right semiring](weight_requirements.md) (`kRightSemiring`) that is
$k$-closed on epsilon cycles, and support `Plus`, `Times`, `ApproxEqual`, and
`Member()` (via [RmEpsilon](rm_epsilon.md)), `Quantize()` and `Hash()` (via
`FactorWeightFst`), and `Weight::ReverseWeight`, `NoWeight()`, and `operator<<`
(via `GallicWeight` and `FromGallicMapper`).

## Usage

```txt
enum EpsNormalizeType { EPS_NORM_INPUT, EPS_NORM_OUTPUT };
```

```cpp
template <class Arc>
void EpsNormalize(const Fst<Arc> &ifst, MutableFst<Arc> *ofst,
                  EpsNormalizeType type = EPS_NORM_INPUT);
```

```bash
fstepsnormalize [--opts] a.fst out.fst
 --eps_norm_output: Normalize output epsilons (def: false)
```

## Examples

### A:

![Input FST.](images/epsnormalize1.jpg)

### (Input) Epsilon Normalize of A:

![Result of EpsNormalize(A).](images/epsnormalize2.jpg)

```bash
EpsNormalize(A, &B, EPS_NORM_INPUT);
fstepsnormalize a.fst out.fst
```

## Complexity

TBA

## References

*   Mehryar Mohri.
    [Generic epsilon-removal and input epsilon-normalization algorithms for weighted transducers](http://www.cs.nyu.edu/~mohri/postscript/ijfcs.ps),
    *International Journal of Computer Science*, 13(1): 129-143, 2002.
