# Shadowbot Logic (SBL)

SBL is a small, deterministic domain-specific language for describing search
policies. It is not an evaluation function and it does not train or modify
SBNNUE3. The C++ engine remains responsible for move generation, search,
legality, repetition handling, and score calculation.

## First version

SBL v1 is a line-oriented rule format. Keywords and identifiers are
case-insensitive. A hash begins a comment. Each statement ends with a
semicolon.

```text
RULE mate_in_one => play_fastest_mate;
RULE forced_mate => play_fastest_mate;
RULE forced_draw => preserve_draw;
RULE losing => maximize_draw_chances;
RULE tablebase_available => use_tablebase_result;
DEFAULT => normal_search;
```

Supported triggers:

- `mate_in_one`
- `forced_mate`
- `forced_draw`
- `losing`
- `tablebase_available`

Supported actions:

- `play_fastest_mate`
- `preserve_draw`
- `maximize_draw_chances`
- `use_tablebase_result`
- `normal_search`

A trigger may appear at most once. An omitted trigger uses the default
action. Invalid programs are rejected with a line-numbered error; parsing
never partially changes the active policy.

## Search semantics and safety

The language is intentionally not allowed to assert that a position is
lost or drawn merely because a heuristic score crosses a threshold.
`forced_mate` and `forced_draw` must only be raised by a completed proof
from search or a trusted tablebase result. An interrupted or depth-limited
search is `unknown`, not a proof.

SBL is a policy-description foundation. A rule only has an effect once the
corresponding search detector and action handler are connected to the engine.
The parser alone does not claim to add Elo or to prove multi-ply mates.
