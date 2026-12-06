# Team working agreement

The repository was assembled on one workstation, so the initial history is split
by component and credits the component owner through Git `Co-authored-by`
trailers. That reflects the shared build session; it does not claim that each
person typed every line in that component. Future changes should still be
committed from the account that made them, so the history stays readable. Do not
rewrite history with `git push --force` after other people have cloned the
repository.

## Suggested ownership

| Member | Files to own | First commit |
|---|---|---|
| Arkaan (`arkaanp`) | `code/pet/`, `code/common/protocol.h` | Review the relay and dedupe logic, run a two-collar bench test, add the result to `docs/`. |
| Michael (`mishaws`) | `code/master/`, `website/` | Fill `secrets.h`, test `/api/pets` and `/api/command`, record the gateway IP and Blynk result. |
| Otniel (`niel64`) | `docs/wiring.md`, `docs/images/` | Photograph the final collar and gateway, confirm the pin map, and commit the images. |
| Joshua | `report/`, integration | Keep the report and build log in sync with the final firmware. |

## Commit routine

```bash
git pull --rebase
git add <your files>
git commit -m "collar: verify relay path on bench"
git push
```

If two people edit the same file, pull before pushing and resolve the conflict
locally. The repository should never need a force push.
