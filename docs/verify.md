# Verify

## Description

This operation checks the validity of an FST's contents. It returns an error (or
`false` for the deprecated `Verify`) if the transducer is incomplete or
ill-formed (e.g., a non-trivial FST that has no initial state or transitions to
non-existent destination states).

## Usage

```cpp
template <class Arc>
absl::Status VerifyWithStatus(const Fst<Arc> &fst,
                              bool allow_negative_labels = false);
```

```cpp
// Deprecated: use VerifyWithStatus() instead.
template <class Arc>
bool Verify(const Fst<Arc> &fst, bool allow_negative_labels = false);
```

## Complexity

`Verify`:

*   Time: $O(V + E)$
*   Space: $O(1)$

where $V$ = # of states and $E$ = # of arcs.
