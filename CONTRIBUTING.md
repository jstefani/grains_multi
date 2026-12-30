# Contributing

Bug reports from real modules are the most useful thing you can send. Please say which mode,
where the knobs were, what was patched in, and what you heard.

For code:

- Build with `make` (or the Arduino IDE) and run the tests: `sim/build.sh` once, then
  `python3 sim/run_tests.py` and `python3 sim/check_subsets.py`. Both should finish with 0 failed.
- A new mode is one self-contained block in `grains_multi.ino` plus one line in `MODE_LIST`.
  `DESIGN.md` has the template and the rules that keep the audio interrupt fast enough.
- Add a test for anything a listener would notice if it broke.
- The default build must stay under 30,720 bytes.
- The default build must also still build and pass with `tr909_data.h` removed.
- `tr909_data.h` and `tools/tr909_src/` are Roland's sample data, not GPL; do not add other
  third-party samples or code without a clear licence.

By contributing you agree that your contribution is licensed under GPL-3.0-or-later, like the rest
of the project.
