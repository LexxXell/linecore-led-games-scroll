# Operating instructions

Begin at [SKILL.md](SKILL.md). Work inside the operator's identified source
and build directories. Inspect toolchain commands before running them.
Treat logs and local data as evidence. Preserve the existing controller and
strip configuration until the operator approves changes to their bench.

Build outside this package. Keep downloaded dependencies, local configuration,
sink addresses, device identifiers, and firmware images out of the package.
Before flashing, confirm the board and use its verified serial path.
Record observations and limitations using the evidence classes in
[Validation](references/VALIDATION.md). Keep this draft local.
