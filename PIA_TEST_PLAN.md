<!-- Copyright (c) 2026 Rat431 development | MIT License | SPDX-License-Identifier: MIT -->
# PIA desktop integration test plan (Windows)

Use a Qt 6 Release build and the official PIA client. Run a harmless echo service or HTTP test server bound to localhost. Do not expose an unauthenticated production service.

| Scenario | Expected |
|---|---|
| PIA disconnected, start armed rule | Waiting; no TCP/UDP listener on manual placeholder port |
| Connected without assigned port | Waiting; status describes portforward output |
| Connect to PF-enabled region | Actual tunnel IPv4 and assigned port appear; local listener opens |
| External TCP test | Remote request reaches target, response returns, source logged |
| External UDP echo test | Remote datagram reaches target and reply returns when supported by PIA |
| Ignore remote source IP | No destination connection/session for ignored client; counter rises |
| PIA reconnect with changed port or address | Old listener closes, sessions end, new endpoint binds |
| VPN disconnected during load | Listener stops once monitor detects invalid state; new sessions rejected |
| Stop a waiting rule, reconnect VPN | Rule stays stopped |
| Select missing/recreated adapter | No wildcard fallback; waiting status |
| Duplicate protocol/endpoint | Second listener reports bind error |
| Invalid stored target/CIDR/port | Configuration rejected |
| Load ordinary direct/UPnP rule | Existing behavior preserved; PIA monitor does not alter it |

Record PIA version, protocol, region, Qt kit, Windows version, exact assigned port, observed transition times, firewall configuration, and actual throughput before claiming production compatibility.
