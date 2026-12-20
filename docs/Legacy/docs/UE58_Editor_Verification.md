# UE 5.8 Editor verification

The active verification target is the Launcher 5.8.4 build (CL 58902052).
Use that installation's direct UnrealBuildTool executable after the editor
and build processes have exited.

The project association is 5.8. The game, editor, and server targets use
BuildSettingsVersion.V7 and EngineIncludeOrderVersion.Unreal5_8. The baseline
upgrade is recorded in commit `ece4032b`. The subsequent GASP Mover migration,
player animation changes, and moving-ship boarding validation are recorded in
[the player locomotion audit](Player_Locomotion_Audit_2026-11-16.md).

## Client replication

The baseline contains 150 client startup-actor rename warnings per run.
The affected actors are mounted cannons, chest triggers, boarding points,
and a room return point. The pool marks replicated children of retirable
authored enemy ships for server spawning before level replication starts.
Clients discard their map-loaded copies and receive the live replicas
from the server. Two client PIE runs produced no rename warnings during
play and seven during PIE teardown. The latter matched four cannons, two
boarding points, and one return point attached to the player ship. Both
runs exited with code zero. The client saw twelve enemy chest triggers
attached to pooled ships.

The player ship now uses the same server-spawned child setup. Its
distance-based relevancy still applies to the children. To check that
they arrive in gameplay range, move the authoritative client pawn near
the ship, allow the next replication updates, and compare the server and
client child slots, attachment parents, and active boarding shapes.
The `InstalledShipAuditNearby` and `InstalledShipAuditNearby2` runs matched
all eight slots in `Lvl_CY`, produced no network warnings through
editor shutdown, and both returned zero.
`InstalledCannonPossession2` sent the normal cannon-board gameplay event
on the server after the client joined. The server possessed the cannon,
and the client received a locally controlled cannon pawn. The run exited
with code zero. This covers the boarding event and possession replication;
the input trace can be exercised separately from the viewport.

`InstalledClientReconnect2` disconnected and rejoined the same local
dedicated PIE server while its world stayed active. After reconnecting,
the client received all eight ship child slots at gameplay distance.
The process exited with code zero and emitted no network warnings.

The same build ran `FinalShipManual1` and `FinalShipManual2` from the
normal Korean editor UI. Both logs show a client join, PIE world teardown,
and normal log closure. Both Windows process exit codes were zero. Each
run retained two HTTP shutdown warning lines for one analytics request.

## Korean startup smoke tests

`ClassFeatureEditor` loads in the Default phase, before the editor startup
smoke tests. Its test delegates select the invariant culture for the
startup suite, which includes UnifiedError and StructuredLogFormat cases
that compare localized output to source-language literals. The module
restores the full culture state at the end of the suite. Confirm that the
editor starts in Korean and that the suite emits neither assertion
errors nor a duration warning.

## HTTP shutdown warning

Each of the two baseline client PIE runs logged one outstanding analytics
POST as two warning lines. `FEngineAnalytics::Shutdown` releases its
provider. The provider destructor calls `EndSession`, which queues the
upload. `FHttpManager::Shutdown` then reports pending requests before
flushing them. Inspect both `ClientPostfixManual1.log` and
`ClientPostfixManual2.log` under `Saved/Logs/UE58Upgrade` for this sequence.

The analytics provider owns the shutdown request lifecycle. Its existing
`BlockUntilFlushed` returns no completion status and can time out with
requests still pending. A fix needs to cover completion and cancellation
before HTTP module shutdown. Verify both reachable and unavailable analytics
endpoints, including shutdown duration and whether cancellation has completed.

The public engine analytics shutdown delegate fires before the session
summary is sent. Ending the provider there clears the session ID used
by the summary sender. HTTP shutdown is global and unbinds request
delegates before flushing. The remaining warning therefore needs a
provider-owned drain after the summary and final session event are queued.

For the Launcher build, the editor module gives the HTTP worker a bounded
drain in `OnPreExit` after engine analytics and Slate teardown. It polls
the public queue and in-flight counters and pumps HTTP completions for
roughly two seconds at most. The normal HTTP shutdown handles requests
still pending after this grace period. Test both a regular client session
and a reconnect with verbose HTTP diagnostics and confirm that module
shutdown finds no outstanding requests.

`HttpDrainClient1` and `HttpDrainClient2` passed on installed 5.8.4.
Both Windows exit codes were zero and both shutdown logs reported zero
outstanding HTTP requests and zero HTTP warnings. The second run
reconnected to the same server and matched all eight ship child slots.
The runs still emitted gameplay movement warnings before shutdown.
Offline shutdown and the default manual UI on this build remain untested.

The reconnect run also had a pending `generate_204` GET from the
editor Home Screen. The installed MainFrame binary contains that URL,
and `SHomeScreen::CheckInternetConnection` creates the matching request.
The widget stops its polling timer and unbinds the completion delegate
at destruction, then releases the request and retry manager. Neither
destructor cancels the underlying request. This explains the second
request reported by HTTP shutdown. The fix belongs at request ownership
in MainFrame. Verification should close the Home Screen with one probe
in flight and check that it drains or cancels before HTTP teardown.

## Runtime acceptance

Build the project editor target and run the existing project automation
suite. Check its failure and warning counts.

Launch the editor normally with the Korean OS locale. In at least two
independent editor processes, join multiplayer PIE as a client, move the
character, stop PIE, and close the editor using its UI. Record each editor
process's Windows exit code and keep its log. Repeat the previously
reproducible scripted exit separately to cover the deferred Slate update.
Check for access violations even when the editor log ends normally.

For the scripted run, set `SW_CLIENT_REPORT` to a unique report filename
and launch with `-ExecutePythonScript=<absolute scenario path>` pointing to
`Scripts/Diagnostics/Verify-UE58ClientPIEScenario.py`. Its PIE settings
must already select Play as Client. The scenario releases the Python
keep-alive only after PIE stops. The startup runner then completes its
notification and schedules editor exit.

On Launcher 5.8.4, two runs that also called `quit_editor()` from the
Slate callback returned `0xC0000005` after the log closed. With the same
client movement scenario and the runner handling shutdown, both runs
returned zero. The earlier native trace captured a read violation in
`ntdll.dll` with Core and Slate frames. Launcher binaries in this
installation lack Slate debug symbols.

Store a results file next to the default editor logs with one
`log-stem exit-code` pair per line, then run
`python Scripts/Diagnostics/Verify-UE58ClientPIE.py <results-file>` from the
project root. This checks the lifecycle markers, startup language, warning
and error counts, and process exit codes. Check actual character movement
and replication in PIE as part of the playthrough.
