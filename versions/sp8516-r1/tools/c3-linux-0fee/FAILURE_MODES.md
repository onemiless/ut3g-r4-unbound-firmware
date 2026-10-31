# Publication/operation failure gates

Written before assembling this tool package:

- Wrong board serial/Flash UID/chip, unsupported USB mode, occupied/mounted storage, or unsafe/offroad state: stop before Flash writes.
- Unstable full reads, changed source/config/target hash, unexpected difference sectors: stop before erase/program.
- Interrupted/short USB transfer, failed sector/full readback or protection/register restore: stop; no automatic persistent-write retry.
- SSH interruption: run the write under systemd independently and retain all evidence.
- Same USB version string does not prove new runtime activation: require physical power+USB removal, R1 burst descriptor and three postboot full reads.
- Device-specific full Flash/config/CarParams/calibration/backups must not enter GitHub.
- Missing local imports or firmware, misleading leftover R2 executable code, or undocumented fixed paths: package check/documentation must catch these before publication.
- Packaging checks are host-only; do not call them a new hardware flash/restore/E2E pass.
- Existing hardware proof is one 0FEE board. Do not widen support by deleting its UID/source-image gates.
