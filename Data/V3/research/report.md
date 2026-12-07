# V3 research import report

Written by Tools/v3/import_workbook.py from reference/v3 (workbook v1.2). Do not edit by hand.

- Components 65, faults 73 (38 Core enabled, 35 Extension off)
- Symptoms 73, tests 58, outcomes 73, repairs 73, parts 73
- Output keys 36, wreck profiles 15, recovery events 12, cases 15, audio signatures 73
- Every reference resolved; no duplicate ids.

## Core faults

- F001 C001 Discharged: CrankTorque 0.55 (always)
- F003 C002 Corroded connections: CrankTorque 0.55 (always)
- F004 C003 Internal failure: CrankTorque 0 (always)
- F008 C007 Contaminated fuel: FuelQuality 0.55 (always)
- F010 C008 Crushed line: FuelSupply 0.15 (always)
- F011 C008 Cracked line: FuelSupply 0.55 (always)
- F015 C012 Clogged element: FuelSupply 0.55 (always)
- F016 C013 Clogged element: FuelSupply 0.15 (always)
- F017 C014 Failed delivery: FuelSupply 0 (always)
- F019 C015 Defective nozzle: CylinderBalance 0.55 (always)
- F021 C017 Dirty filter: ColdStartAssist 0.55 (cold)
- F023 C019 Restricted: AirFlow 0.55 (always)
- F027 C023 Broken belt: CoolantFlow 0 (always)
- F028 C023 Loose belt: CoolantFlow 0.55 (always)
- F029 C024 Leaking pump: CoolantRetention 0.55 (always)
- F030 C025 Leaking hose or clamp: CoolantRetention 0.55 (always)
- F033 C027 Fails to open: CoolantFlow 0.15 (always)
- F036 C030 Blocked fins: HeatRejection 0.55 (load)
- F037 C031 Leaking gasket: OilRetention 0.55 (always)
- F039 C033 Sticking plunger: OilPressure 0.15 (always)
- F040 C034 Clogged screen: OilPressure 0.15 (always)
- F041 C035 Failed or worn pump: OilPressure 0 (always)
- F042 C036 Worn rings: Compression 0.15 (always)
- F046 C040 Binding or damaged: ClutchRelease 0.55 (always)
- F047 C040 Out of adjustment: ClutchRelease 0.55 (always)
- F048 C041 Worn friction material: ClutchCapacity 0.15 (load)
- F053 C046 Bent or missing parts: RangeAvailability 0.55 (always)
- F054 C047 Low level: TransferEfficiency 0.55 (always)
- F057 C050 Bent or damaged: DrivelineEfficiency 0.55 (always)
- F058 C051 Excessive play: DrivelineEfficiency 0.55 (always)
- F061 C054 Puncture or flat: WheelGrip 0.55 (always)
- F064 C056 Broken leaf: SuspensionTravel 0.15 (always)
- F066 C058 Worn joint: SteeringPrecision 0.55 (always)
- F068 C060 Low output: BrakeAirSupply 0.15 (always)
- F069 C061 Leak: BrakeAirSupply 0.15 (always)
- F070 C062 Leak or restriction: BrakeEfficiency 0.15 (always)
- F071 C063 Seized brake: RollingDrag 0.8 (always)
- F073 C065 Seized or misadjusted: ParkingBrake 0.55 (always)
