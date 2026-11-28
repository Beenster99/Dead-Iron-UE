# Recce and job classes

Owner: the "Build recce and job classes" thread (contract plan stage C3 groundwork; plan
https://claude.ai/artifact/ByY2zcbK8E9K86EbdWKPDD, interfaces /mnt/project-files/contracts/interfaces.md).
Folders: `Source/DeadIron/Sim/Severity`, `Source/DeadIron/Severity`, `Data/Severity`, `SimTest/Severity`.
Help topic `job-classes`.

Dead Iron's `src/sim/severity.ts` at 64766a9, ported. Every fault says what putting it right takes
(`FaultDef::Needs`, Sim/Fix/Faults.h), and a truck in trouble is the worst of what is wrong with her, one of
four classes of job:

| Class | Name | What it takes |
|---|---|---|
| 1 | Quick fixes | Mended with what a truck carries (tools, supplies) |
| 2 | Carried parts | A part carried out to her (a starter, a radiator, a wheel) |
| 3 | A crane job | A major part lifted in (her engine) |
| 4 | Low loader or tow | Not mended out there (a stripped gearbox) |

A part missing from one of her catalogue slots (`slots` in her Data/Sim/Vehicles JSON, a wheel slot one per
wheel) counts too: an axle or a part over `handMost` kg (her register's place mass: an engine, the Ranger's
160 kg gearbox) as a crane job, any other as carried parts. Body panels are not catalogue slots.

Nothing in the game says a truck's class. The scouts work it out and report it; the board says what each
reported class needs brought out. The names, the "bring" lines, which classes an estate deals, the 25 m
lock and the 60 pound pay for a good report are in `Data/Severity/severity.json`.

## The plain code (`Sim/Severity/Severity.h`)

- `SeverityOf(Subject, Tuning)`: her class now (0: nothing the classes count).
- `Stream(Seed)`: Dead Iron's Park and Miller stream (the same seed, the same numbers).
- `EstateClasses(Seed, N)`: N trucks' classes, all different while there are classes enough, shuffled.
- `DealClass(Subject, Cls, Seed)`: one fault of exactly that class dealt on top if she is less (only faults
  her kind has, that the sim models and that are dealt to wrecks); returns `Found`: where she lay and her class.
- `DealJobs(Subjects)`: Dead Iron's dealJobs, the classes shuffled by where they all lie.
- `ReportOpen`, `Reports`: a report (1..4, 0 takes it back) may be made while she lies within `lockFrom` m of
  where she was found; `Good` when it is the class she was found as.

`SimTest/Severity` checks the classes from faults and missing parts, the stream, the dealing (same seed same
jobs, one of each class for four trucks, only faults her kind can have), and the reports and their lock.

## In Unreal (`Source/DeadIron/Severity`)

- `UDISeveritySubsystem` gives every truck (not a trailer) a `UDISeverityComponent` and every player a
  `UDISeverityHands`. Host only:
  - `HostMakeJob(Truck, Cls, Seed, Name)`: makes her a job; dealt once the fixing has dealt how she was found
    (her first tick). The contract posters (CB call-ins, chance encounters, the director) call this.
  - `HostClassNow`, `HostClassFound`, `HostReport`, `HostGoodReport`, `HostPayIfGood`, `HostForget`.
  - A good report is paid once (through `UDIContractSubsystem::HostAward("scouted:<truck>", ...)` when the
    contract core is in the build) when she has been put right, or when the contract system calls `HostPayIfGood`.
- `UDISeverityComponent` (replicated): is she a job, her name on the board, the report and who made it,
  whether it may still change, whether it was paid. Never her class.
- `UDISeverityHands::ServerReport(Truck, Cls)`: the board's buttons and the test send reports through it.
- `SDIReportsPage`: the noticeboard's **Reports** page (order 25, after Contracts), registered through
  `DIBoardPages::Register` once the contract core's board pages are in the build (`__has_include`).

Saved with the game: section `"severity"` of `UDISaveGames` (the jobs, where and what each was found, the
reports and whether paid), put back on the trucks by name or on the one nearest where each was found.

`UDIFixComponent` gained `HostReady`, `HostFixState` and `HostRepublish` for this.

## The check

`Tools/recce_test.ps1 -Editor <UnrealEditor.exe>` (Yard, two windows, about 3 min): see
`Source/DeadIron/Severity/DIRecceTest.h`. Host passes: joined, classes, report, locked, paid, in-bed,
out-of-bed, in-trailer, done. Guest passes: guest-sees-report, guest-locked, guest-paid,
guest-sees-it-in-her-bed, guest-sees-it-in-the-trailer, guest-done. It covers carrying parts too (Docs/Cargo.md).

## Not done yet

- No CB radio report yet (the radio thread can call `UDISeverityHands::ServerReport`).
- Rumoured wrecks and parts on order (shop thread) are later C3 pieces.
