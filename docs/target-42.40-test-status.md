# Target 42.40 offset test status

Observed on October 22, 2026 against the running `win-gaming` VM and
`++Fortnite+Release-42.40-CL-59343437-Windows`:

- The external Dumper-7 fork generated the reflected C++ SDK, object/property
  dumps, and USMAP in `/home/andrew/programs/Dumper-7-VGK/SDK/42.40-CL-59343437-Fortnite`.
  Its output validator passed 9,170 class headers and 2,278 struct headers.
  This is a reflected offset reference; the generated guest runtime helpers
  still lack protected `GObjects` and `ProcessEvent` implementations.
- The old `GEngine` RVA `0x1B157C88` pointed into executable data, and its
  `GameViewport` read failed. The new `0x1B098778` pointed to the live
  `FortEngine` object and matched 1,062 RIP-relative instruction patterns in
  the captured executable image. `FortEngine+0xB70` pointed to the `FortGameViewportClient`
  object, whose `+0x78` world pointer matched the SDK object dump. The world
  `+0x1D0` GameState and `+0x248` GameInstance pointers also matched it.
- After updating `GEngine`, `winshipping --offset-probe` returned success and
  read a PlayerArray with a valid data pointer, 408 entries, and capacity 512.
  A later read-only actor run saw 447 raw entries and 10 to 13 positioned pawns.
  Its actor positions changed plausibly across consecutive frames. After the
  live game changed worlds, the same global followed the new World/GameState
  chain and read a one-entry PlayerArray.
- The 42.40 SDK and live player-state bytes place `TeamIndex` at `0xF69`; the
  old `0xF61` read zero. The read-only actor pass changed from every positioned
  pawn showing team zero to distinct team values, including five and nine.
- The live local pawn had a held pickaxe at `CurrentWeapon+0x9D0` while the old
  `+0x9A0` was null. Its `WeaponData+0x648` pointed to the matching item
  definition in the SDK object dump. The old `+0x608` pointed to a different
  object. `CustomDepthComponent+0x4C38` pointed to the named custom-depth
  component, while old `+0x4AF8` pointed to a cosmetic information component.
  The SDK also moved `CurrentVehicle` to `0x2C60` and pickup-parent rarity to
  `0x37C`; both were null or unavailable as live examples in this session.
- The first live `--boxes --debug` run activated the TU104 retained display plane
  but projected no boxes: the old world camera and clock fields read unrelated
  pointers. Read-only samples established a `+0x10` move of the camera location
  pointer, encoded rotation pointer, and world clock to `0x178`, `0x188`, and
  `0x198`. The old mesh render-time field was also stale; the live render-time
  pair is at `0x548/0x54C`, with the on-screen lane at `0x54C`.
- After updating those offsets and rejecting implausible camera values,
  `make -j4 all test-native test-retained` passed. A live `--boxes --debug` run
  attached to target process, activated the TU104 retained plane at
  1920x1080, and reported 9 projected boxes from 12 eligible targets with 352
  submitted frames, no camera failures, and no dropped retained frames in its
  first measured second. User-visible alignment and longer-run stability remain
  to be confirmed. Player highlighting writes, aim writes, and other unreflected carry-forward
  fields were not validated in this test.
