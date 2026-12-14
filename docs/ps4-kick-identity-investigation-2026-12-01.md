# PS4 target match-kick and title-data investigation

Local date: 2026-12-01. Target: the current target `CUSA07022` package `05.28` on PS4 firmware `14.02`. This report distinguishes title-side observations, user reports, and unresolved server behavior. It does not contain raw MAC addresses, account IDs, auth tokens, MachineId values, or request headers.

## Before the title-data reset

The user reported an immediate generic VPN/machine kick after using a fresh PSN account, a fresh Epic account, and a phone hotspot connected to the PS4. Those account and network changes were reported by the user; the title log cannot independently attest to their novelty. The current title-side Winshipping agent remained loaded during the test.

the current target PID 235 reported 18 `sceNetGetMacAddress` calls and 18 replacements through the patched eboot and EOS import slots, with zero unreplaced or disabled calls. The startup `LogInit: DeviceId` matched the configured replacement MAC-derived digest and did not match the real MAC-derived digest. This proves the observed local getter and startup-log behavior, not which HTTP headers reached the server.

PID 235 entered a Creative match at 04:34:40.763 UTC and logged `ClientWasKicked` at 04:35:19.401 UTC, about 38.6 seconds later. The same disconnect flow logged `PartyKickPlayerCheating`; the textual reason listed VPN, machine, lag, and cheating possibilities. A 6.75-second game hitch and network tick gap preceded the kick. The party reason key is a client-side classification; the log does not expose the server's selected predicate. The adjacent `ConnectionTimeout` was logged during teardown and does not by itself identify the initial cause. The private read-only log capture is `/tmp/ps4-fortnite-current-pid235-unrealengine.log` (not committed).

The title log confirmed a PSN account login and delivery of a platform `AuthTicket` to the game server. Static analysis of the saved eboot traces `sceNpAuthGetIdTokenV3` into Sony Identity's caller-supplied callback, but has not resolved the callback's concrete network sink or the token's claims. [Epic's EOS console guidance](https://dev.epicgames.com/docs/epic-online-services/trust-and-safety/anti-cheat-interfaces/anti-cheat-interfaces) describes vendor platform-ticket validation, and [Sony's privacy policy](https://www.playstation.com/en-sk/legal/privacy-policy/) describes console-device association. Sony-side device association remains possible without a direct IDPS import in the current target; neither document establishes it as this kick's cause. See the [identifier audit](ps4-target-identifier-audit.md).

## User-requested reset and next launch

The exact title directory contained `/user/download/CUSA07022/download0.dat` (4 GiB logical size) and `/user/download/CUSA07022/download0_info.dat` (8 bytes). The companion is named `download0_info.dat` on this console. The 4 GiB file mounted as `/download0` inside the current target. Before deletion, the game log reported 822,563,360 bytes across 1,058 files there, including user settings, installed bundle manifests, and the `KeyValueStore.ini` that had held Unreal's MachineId. This was a reset of a title-data container, not an isolated identifier file.

After the current target was confirmed closed, both files were first renamed to backup names. The user then explicitly requested permanent deletion without keeping backups. Both backup names were deleted, and FTP showed the title directory empty. The PS4 recreated both original filenames at approximately 04:46:43 UTC during the next launch. No backup of the deleted 4 GiB container remains.

On 2026-12-02, with the current target closed, the user requested the same reset again. FTP confirmed the two current files were `download0.dat` and `download0_info.dat`; both were deleted directly, without backups, and the title directory was verified empty. The new ShellUI menu was loaded and the staged game agent was selected for the target game's next launch. No post-reset title launch or match outcome has been observed for this second reset.

The first post-reset title process exited. The user reported fixing DNS, then launched again. The current target PID 249 reached the lobby, completed bundle-source initialization without an `ESP-DIST-001` or distribution-root error in the sampled log, and logged a new Unreal MachineId that differed from the PID 235, PID 125, and PID 140 captures. The remounted `KeyValueStore.ini` later contained bundle-download timing metadata but no MachineId entry. PID 249's startup DeviceId still matched the configured replacement MAC-derived digest. The private read-only post-reset log is `/tmp/ps4-fortnite-pid249-match-monitor.log` (not committed).

PID 249 entered a Creative match at 04:50:43 UTC. Through at least 04:55:45 UTC there was no `ClientWasKicked`, `PartyKickPlayerCheating`, or long network tick gap. The log recorded a return to the frontend at 04:55:30 with an empty reason and end-game duration of 286.9 seconds. The MAC hook remained active after the match with 11 of 11 observed calls replaced and zero unreplaced calls; no new MAC getter call occurred during this match. This is one successful several-minute match after the reset. It does not prove a permanent change in account or console status.

## What the observations distinguish

| Candidate | Evidence | Remaining limit |
| --- | --- | --- |
| Physical MAC-derived DeviceId | PID 235 and PID 249 both logged the configured replacement; all observed getter calls were replaced. | The previous kick still happened, so changing this local value alone was insufficient. Network transmission of each constructed header was not observed. |
| Unreal MachineId or other `/download0` state | The reset removed the mounted store and PID 249 logged a different MachineId; the next Creative match lasted several minutes. | The whole container was deleted, DNS was fixed, and time passed. The experiment cannot isolate MachineId from cached content, network repair, or a temporary restriction expiring. |
| `X-Epic-MachineID` | A Sidecar header builder reads a request object's `+0x48` field. | Its writer is unresolved. No direct call from that builder to the Unreal MachineId getter was found; the header name does not prove equivalence. |
| Sony platform identity | The title uses PSN account and auth APIs and sends a platform ticket during login. | No direct title import for IDPS, OpenPSID, or console serial was found in the bounded audit. Sony service internals and token claims were not observed. |
| Modified-client integrity | Both match attempts had the title agent and import-slot MAC patch active. | No unmodified match control exists. The current logs show no specific integrity or sanction code. |
| Network or processing stall | A 6.75-second hitch and net tick gap immediately preceded the old kick; the post-reset match had no long net tick gap. | PID 249 had other game hitches, and the DNS fix occurred between tests. A stall cannot be assigned as the sole cause. |

The result supports a changed match outcome after the title-data reset and DNS repair. It does **not** establish a missing console-level identifier or prove that deleting `download0.dat` is an identity-specific remedy. A bounded direct-import search is not a search of Sony's authentication service or Epic's server-side correlation. Repeating matches or mutating additional identifiers would add risk without resolving these attribution gaps.
