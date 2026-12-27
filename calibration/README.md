# Forkable calibration and CCRL profiles

This folder is deliberately separate from the live Lichess controller and the
engine's normal defaults. Fork owners can edit these files without changing
production settings.

## SPSA calibration

1. Build two engine binaries: the candidate you want to tune and a fixed
   baseline.
2. Prepare a PGN containing representative opening positions. Use the same
   PGN for every calibration run.
3. Edit `spsa.json` to choose the iteration count, paired openings per
   iteration, search depth, hash size, deterministic seed, and SPSA schedule.
4. Edit `parameters.json` to set each UCI spin option's starting value,
   minimum, maximum, and step.
5. Run from the repository root:

```bash
python training/spsa_tune.py \
  --candidate path/to/candidate-engine \
  --baseline path/to/baseline-engine \
  --openings path/to/openings.pgn
```

The tuner reads `calibration/spsa.json` by default. Override it with
`--config path/to/your-settings.json`; override individual settings with
command-line flags. Parameter-file paths in the JSON are relative to that
JSON file.

The tuner enables `HybridEval` on both engines when that UCI option exists,
because `HybridHCEWeight` otherwise has no effect. It disables each engine's
own book and fixes Threads=1 during calibration. Results are appended to the
configured JSONL output. SPSA results are candidates, not Elo claims: validate
the best candidate in a separate, larger paired match/SPRT before adopting it.

The starter parameter file tunes the existing `HybridHCEWeight` UCI spin
option (0–50). Add more parameters only when they are real, advertised UCI
spin options and have a meaningful effect on the tested engine.

## CCRL preparation profile

Edit `ccrl-profile.json` as a fork-specific preparation checklist. It records
the intended standalone tournament settings separately from the Lichess bot.
It is a reference profile, not a runtime enforcement mechanism: tournament
organizers control the shared opening book, time control, and test conditions.
Before submitting, verify the current CCRL rules and confirm that learning,
private opening books, and runtime teacher dependencies are disabled in the
actual tournament binary.
