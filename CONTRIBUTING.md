# Working rules

How this repository changes, and what stays out of it.

## What goes in git

| Path | In git | Why |
|---|---|---|
| `src/`, `examples/`, `test/` | yes | the library |
| `docs/` (EN and ES) | yes | how to use it |
| `scripts/` | yes | reproducibility |
| `CHANGELOG.md`, `CHANGELOG.es.md` | yes | what changed and why |
| **audit material** | **no** | reports, probes and finding state: see below |
| **bench material** | **no** | firmware, batteries, evidence and scratch space |
| **private keys and certificates with keys** | **no** | generate your own; nothing is published |

## The audit and the bench are not published

This repository is the library and its documentation.  Everything used to review
it and to measure it lives outside: the reports written by an auditor, the probes
that reproduce a defect, the state of each finding, the bench firmwares, the
batteries that drive them and the evidence they leave.

There are three reasons.  Audit reports record the method used to review the code,
opinions about third parties, and details of the bench: that belongs to the person
who paid for the review, not to a public repository.  Bench evidence carries USB
serial numbers and MAC addresses.  And a bench firmware is not an example: it is
written to exercise one board and would be read as if it were a recommendation.

What **is** published is the outcome.  `CHANGELOG.md` says what changed and what it
means for anyone upgrading, and the reference pages in `docs/` carry the figures
that were measured, with the date and the board.  A user needs to know that a
defect was fixed and what the library costs on their board; the instrument that
found it does not have to be in the history.

When a document needs to mention a measurement it says "measured on the author's
bench" and gives the date and the board.  It never points at a file that only the
author has.

## Every bench firmware names its board

While the bench existed in this repository, every firmware named its board in
holding register 0 (`0xB0xx`) and in its console tag, and a script enforced it: a
run that cannot say which board answered is not a measurement.  That rule stays
with whoever keeps a bench; what it produced is in `CHANGELOG.md`.

## Before pushing

```bash
~/.platformio/penv/bin/pio test -e native -e native-transport
./scripts/avr_budget.sh
./scripts/check_no_secrets.sh
./scripts/check_examples.sh
./scripts/check_links.sh
```

All of them run in CI, so a push that skips them fails there instead.

## Changing history

Do not rewrite published commits for anything but a real leak.  It changes every
hash, breaks links, and leaves the old objects reachable by SHA on GitHub until
their collector runs.  If it is unavoidable:

1. `cp -r .git .git.bak-$(date +%Y%m%d-%H%M%S)` and **verify the copy exists**
   before touching anything.
2. Confirm the remote has everything you are about to drop: `git show origin/main:<path>`.
3. Rewrite, then check per commit, not with `--all` (backup refs and the stash
   keep the old objects alive and make it look like nothing changed).
4. Only then `git push --force-with-lease`.

This process was learned the hard way on 2026-12-05: three failed attempts and a
lost local backup, recovered only because the remote still had the files.
