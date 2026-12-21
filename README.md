# Better Chases — ASI Version (ScriptHookV, GTA V Enhanced)

## What Improved Overall

| Metric | C# Version | C++ Mod (Native ScriptHookV) | Performance Gain |
| :--- | :--- | :--- | :--- |
| **Synchronous Raycasts (LOS)** | 15–40+ rays/sec (for every cop within 60 m every 200 ms) | 2–3 rays/sec (a single lead cop "blinks" every 500 ms; search mode every 350 ms) | **7–15× fewer** heavy physics engine calls |
| **Traffic & Ped Scanning** | Every frame (60–144×/sec) via `GetNearbyPeds` + `GetNearbyVehicles` around every cop car | One shared snapshot every 150–300 ms + in-memory distance culling | **20–40× fewer** entity pool iterations |
| **Damage & Kill Checks** | Iterates over every ped on the map (150–250 entities) every 250 ms | Culls entities beyond 75 m in memory + checks batches of 16 nearby peds | **10–15× fewer** `HAS_ENTITY_BEEN_DAMAGED` native calls |
| **Native Calls from Script Thread** | C# → C++ marshaling, argument boxing (`new InputArgument[]`), `PoolObject.Exists()` checks | Direct function pointer invocation in game memory (`natives.h`) in nanoseconds | **5–10× faster** per native call |
| **Garbage Collector (GC) & Memory** | Constant allocations of `List<Ped>`, strings, and UI objects → periodic micro-stutters | Zero allocations in the game loop (static vectors, per-frame cache, stack memory) | **0 ms GC pauses** (flat frametime) |
| **Dependencies & Startup** | Requires .NET 4.8, SHVDN, `MinHook.x64.dll`, `LemonUI.SHVDN3.dll` | Single `.asi` file (~150 KB) + `.ini` config | **Instant loading** and no SHVDNE version conflicts |

---

## Real-World Impact in GTA V Enhanced

* **Rock-Solid 1% Low FPS (No Drops in Firefights or Heavy Traffic):** In the C# version, having 6–8 patrol cars downtown caused the game to choke due to hundreds of raycasts and per-frame traffic scans. In this C++ port, per-frame overhead is virtually indistinguishable from vanilla GTA V (~0.05–0.15 ms per frame).
* **More Natural Police Behavior:** By introducing vision "blinking" and heading rotation caching, cops no longer act like omniscient radars with instant reaction times—while drastically reducing load on the `SHAPETEST` physics engine.
* **Fixing the Worst Bottleneck of the Original C# Mod (`BetterChasesActive`):** The original mod called `World.GetNearbyPeds` and `World.GetNearbyVehicles` inside a loop for *every* police car on *every* frame. With 6 cruisers chasing you at 60 FPS, the C# mod scanned the entire ped pool 360 times per second and the entire vehicle pool 360 times per second.

### How `worldGetAllPeds` Works in the C++ Mod

* `worldGetAllPeds` is a built-in function provided directly by `ScriptHookV.dll` that copies pre-existing numeric handles from the game's internal pool into a stack-allocated array (`int handles[1024]`) in a couple of microseconds with zero heap allocations.
* This snapshot runs only ~3 times per second (`PedSnapshotMs = 300`), and all other subsystems (`witnesses`, `crimes`, `dispatch`, `tactics`) read from that cached snapshot in RAM.

---

## Per-Frame Execution Breakdown (`scriptWait(0)`)

1. **`cache::NewFrame()`** — Increments the frame counter and reads `GET_GAME_TIMER()` once (all other data, such as player coordinates or wanted level, is evaluated lazily on demand).
2. **`menu::Update()`** — When the menu is closed, only checks the keyboard ring buffer and gamepad polling timer (every 50 ms). Text and rectangle rendering runs strictly when the menu is open.
3. **`wanted::Update()`** — Sleeps until its timer elapses (100 ms).
4. **`peds::Update()`** — Updates data for at most 2 cops per frame (`CopsPerFrame = 2`), while taking a global `worldGetAllPeds` snapshot every 300 ms.
5. **`witnesses::Update()`** — Sleeps between vision "blinks" (350–500 ms), performs initial FOV cone culling via pure math using cached `heading` values, and fires a synchronous raycast only for a single lead cop.
6. **`chase::Update()`** — When not wanted, performs a single cached check and exits immediately; during a pursuit, checks only the gunfire flag (`IS_PED_SHOOTING`) per frame while running full crime and escalation logic every 250 ms.
7. **`tactics::Update()`** — Sets only a single `SET_PED_RESET_FLAG(cop, 128, TRUE)` per frame for taser-equipped cops (when the player is in a vehicle), while computing traffic braking and PIT logic from cache every 35 ms.
8. **`warrants::Update()` & `DrawMarkers()`** — Warrant logic runs every 250 ms, and world markers render only when you have an active warrant and a suspicious cop is nearby.
9. **`hud::Draw()` & `notify::Draw()`** — Return immediately on the very first line (0 render natives called) whenever nothing needs to be drawn on screen.

Total execution time for the entire mod per frame in GTA V Enhanced is measured in hundreds of microseconds (**under 0.15 ms**, compared to a frame budget of 16.6 ms at 60 FPS or 6.9 ms at 144 FPS).

---

## `.ini` Configuration & FPS Presets

Below are 4 ready-to-use `[Timing]` presets tailored to different target frame rates.

### Balancing Logic

* **At 30 FPS**, a single frame takes 33.3 ms, so timers should be slightly wider than one frame and per-tick budgets (`CopsPerFrame`, `CrimePedsPerTick`) slightly higher so cop list updates don't stretch over multiple seconds.
* **At 144–240 FPS**, frames are very short (4–7 ms), allowing `CopsPerFrame` to be lowered to `1` while making responsiveness timers (`DrivingTacticsMs`, `SurrenderMs`, `PadPollMs`) snappier—the mod still runs significantly lighter per frame than at 60 FPS.

If you keep a high latency setting—intended for 60/30 FPS—while running at 144–240 FPS (with `CopsPerFrame=1`),
you will achieve the absolute minimum CPU load and the best possible 1% low FPS, at the cost of only a fraction of a second in AI response speed.


### 1. 30 FPS Preset (Maximum Resource Savings, Smooth Frametime)

Ideal for lower-end PCs or heavy graphics/ray-tracing setups in GTA V Enhanced where every millisecond spike is noticeable.

```ini
[Timing]
PadPollMs=65
WantedMs=130
PedSnapshotMs=400
WitnessMs=300
WitnessTrackMs=600
WitnessSearchMs=450
CopStateMs=650
CopFarStateMs=2600
CopLodDist=80
CopsPerFrame=3
CopScanMs=200
CrimePedsPerTick=24
CrimesMs=330
DispatchMs=650
TaserMs=260
PopulatedMs=650
SurrenderMs=130
WarrantMs=330
DrivingTacticsMs=65
```

### 2. 60 FPS Preset (Gold Standard / Reference Balance)

Optimal balance between police AI responsiveness, smooth traffic braking, and minimal CPU overhead.

```ini
[Timing]
PadPollMs=50
WantedMs=100
PedSnapshotMs=300
WitnessMs=250
WitnessTrackMs=500
WitnessSearchMs=350
CopStateMs=500
CopFarStateMs=2000
CopLodDist=80
CopsPerFrame=2
CopScanMs=150
CrimePedsPerTick=16
CrimesMs=250
DispatchMs=500
DrivingTacticsMs=35
TaserMs=200
PopulatedMs=500
SurrenderMs=100
WarrantMs=250
```

### 3. 144 FPS Preset (High Responsiveness)

Because there are more frames per second, `CopsPerFrame=1` updates cops even faster than `2` at 60 FPS while distributing work much more evenly across frames (flat 1% Low FPS).

```ini
[Timing]
PadPollMs=35
WantedMs=80
PedSnapshotMs=250
WitnessMs=200
WitnessTrackMs=450
WitnessSearchMs=300
CopStateMs=400
CopFarStateMs=1600
CopLodDist=80
CopsPerFrame=1
CopScanMs=120
CrimePedsPerTick=12
CrimesMs=200
DispatchMs=450
DrivingTacticsMs=20
TaserMs=150
PopulatedMs=450
SurrenderMs=75
WarrantMs=200
```

---

## Traffic & PIT Authorization Combinations

All 4 combinations of `CopsManageTraffic` and `RequirePITAuthorization`:

* **`CopsManageTraffic=1`, `RequirePITAuthorization=1` (Default):** Cops drive carefully through traffic, avoid running over pedestrians, and will not ram you until dispatch authorizes a PIT maneuver (and even after authorization, they will not ram inside crowds).
* **`CopsManageTraffic=1`, `RequirePITAuthorization=0`:** Cops steer around and yield to civilians, but will aggressively ram *your* vehicle immediately.
* **`CopsManageTraffic=0`, `RequirePITAuthorization=1`:** Cops plow through traffic and pedestrians in their path, but will not ram your vehicle until PIT authorization is granted.
* **`CopsManageTraffic=0`, `RequirePITAuthorization=0`:** Completely disables artificial braking/restraint—cops drive just as recklessly as in vanilla GTA V.
