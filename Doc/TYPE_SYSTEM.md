# N.A.A.G. Optional Type System (`Doc/TYPE_SYSTEM.md`)

## 1. Overview & Backward Compatibility
N.A.A.G. Phase 3 introduces an **optional, gradual static type system** enforced at compile time (`nvm`, `nvm compile`, `nvm check`, `nvm build`) without executing user programs.
- **100% backward compatible:** Untyped `.ng` programs continue working identically with dynamic typing.
- **Zero `.ngc` v1 breakage:** Type checking runs during compilation and emits standard `.ngc` v1 bytecode.

## 2. Type Categories
- `number` (aliases: `integer`, `float`)
- `text` (alias: `string`)
- `bool`
- `list` and homogeneous generic `list<T>` (e.g. `list<number>`, `list<text>`, `list<bool>`)
- `dict`
- `khali` (null)
- `any` (dynamic escape hatch)
- Nullable suffix `?` (e.g. `text?`, `number?`) allowing `khali`.

## 3. Syntax
```ng
kaam add(a: number, b: number) -> number {
    wapas a + b
}

shuru {
    count: number = 10
    label: text = "A.R. Labs"
    scores: list<number> = [90, 95, 100]
    opt: text? = khali
    dikha(add(count, scores[0]))
} khatam
```

## 4. Local Type Inference & Static Checking
- **Local inference:** Literals, `number(...)`, `text(...)`, `puch(...)`, comparisons/boolean expressions, and typed function calls propagate their static type.
- **Checked errors (with Line & Col):**
  - Assigning an incompatible type to an annotated variable (`x: number = "abc"` or subsequent `x = "abc"`).
  - Passing an incompatible argument type to a typed `kaam` parameter.
  - Returning an incompatible type from a function with `-> ReturnType`.
  - Incompatible element types in `list<T>` literals (`nums: list<number> = [1, "two"]`).
  - Unsupported binary arithmetic on statically known non-numeric types (`10 - "abc"`).

## 5. Unsupported / Future Features
- User-defined generic `kaam<T>` type parameters.
- Union types (`number | text`).
- Nested generic collections (`list<list<number>>`) — currently rejected with a clear compile-time error.
- Static return-type checking for built-in native functions (`StdLib` returns `any` statically).
