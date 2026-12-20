# CUI vendoring record

- Upstream: <https://github.com/yappologistic/CUI>
- Release: `v1.5.0`, commit `f9597a30d3bba4f7ef3e0f918e31c28bdcd4d2a3` (tag checked with `git ls-remote`).
- `cui.c` and `cui.h` are the official release's amalgamation assets, not modified locally.
- SHA-256: `cui.c` = `2d730b79c279567b619431b929c76845c366118085b833de4eabc518fa2d7c7a`; `cui.h` = `4882d7d1c67edb53aa58eb9f842886154f6dfba55192b37e406846dab9247afc`.
- `LICENSE` and `THIRD_PARTY.md` come from that commit. Additional license files for embedded fonts and Unicode data are included alongside them. Keep these notices with redistributed builds; check the final package's contents and obligations before release.
- The prototype uses the amalgamation to avoid making CMake a prerequisite of the IDE itself. This does not change the planned CMake default for user-created multi-file projects.
