<!-- Copyright (c) 2026 Rat431 development | MIT License | SPDX-License-Identifier: MIT -->

# ColdPort

**Native TCP/UDP port forwarding, VPN adapter binding and network traffic monitoring.**

![License: MIT](https://img.shields.io/badge/license-MIT-blue.svg) ![C++17](https://img.shields.io/badge/C%2B%2B-17-00599C.svg) ![Qt](https://img.shields.io/badge/Qt-6.2%2B-41CD52.svg) ![Windows](https://img.shields.io/badge/platform-Windows-0078D4.svg) ![Status](https://img.shields.io/badge/status-experimental-orange.svg)

Developed by **Rat431 development** · Released under the **MIT License**.

ColdPort is an open-source, Windows-focused desktop network relay written in C++17 using Qt 6. It forwards incoming TCP connections and UDP datagrams from a configurable local listening endpoint to another application or network host. Its independent, asynchronous forwarding engine does not depend on Windows `netsh portproxy` for relaying traffic.

ColdPort brings together multiple forwarding rules, provider-independent VPN adapter selection, IPv4/IPv6 support, source IP filtering and logging, router port mapping, and configurable high-concurrency networking in one graphical application. It is intended for developers, network administrators, self-hosters and authorized networking labs.

> **Development status:** Experimental source release. The implementation and regression test sources are included. Session limits are configurable ceilings, not benchmark results.

## Contents

- [Editions](#editions)
- [Features](#features)
- [Architecture](#architecture)
- [Requirements](#requirements)
- [Build and installation](#build-and-installation)
- [Quick start](#quick-start)
- [VPN forwarding](#vpn-forwarding)
- [Internet and router forwarding](#internet-and-router-forwarding)
- [Source IP filtering](#source-ip-filtering)
- [Logging and monitoring](#logging-and-monitoring)
- [Configuration and validation](#configuration-and-validation)
- [Performance tuning](#performance-tuning)
- [Testing and benchmarking](#testing-and-benchmarking)
- [Troubleshooting](#troubleshooting)
- [Security and limitations](#security-and-limitations)
- [Project structure](#project-structure)
- [Roadmap](#roadmap)
- [Contributing](#contributing)
- [License](#license)

## Editions

| | Standard Edition | Terminal Edition |
| --- | --- | --- |
| Version | 1.7.0 | 1.8.0 |
| Interface | Native Qt Widgets | Dark, Linux terminal-inspired Qt Widgets |
| Forwarding engine | TCP/UDP, asynchronous workers | Same core networking features |
| VPN / UPnP / IP filters | Included | Included |
| Visual customization | Qt Designer forms | Qt Designer forms, embedded QSS and icons |
| Executable | `ColdPort.exe` | `ColdPort.exe` |

Both editions are named **ColdPort** and use the same settings namespace and JSON format. Choose one edition to build and run at a time to avoid listener conflicts and concurrent configuration writes. The Terminal Edition is a visual redesign, not a Linux-specific port; see [THEME.md](THEME.md) in that edition for customization instructions.

## Features

| Area | Capabilities |
| --- | --- |
| Forwarding | Bidirectional TCP stream relay and UDP datagram relay; local or remote unicast destinations |
| Addressing | IPv4 and IPv6; DNS hostnames for TCP targets; numeric UDP targets |
| Rule management | Add, edit, remove, start/stop individual rules or all rules; up to 256 configured rules |
| VPN | Select a network adapter, bind IP and local tunnel port; monitor address availability; automatic rebinding; optional PIA port discovery |
| Internet access | Explicit IPv4 UPnP router mapping, separate WAN/LAN ports, conflict checks and Windows Firewall command generation |
| Filtering | Per-rule `QListWidget` denylist; individual IPs, CIDR subnets and duplicate detection |
| Performance | Dedicated event-loop thread per running rule, bounded TCP queues, backpressure, batched UDP processing and configurable session limits |
| Monitoring | Active rules, sessions, transferred bytes, traffic rate, ignored traffic and observed failures/drops |
| Logging | Source IP and port, protocol, timestamps and connection/session events; rate limiting and UTF-8 export |
| Persistence | QSettings, JSON import/export, rule auto-start on application launch and system tray integration |
| Validation | Character filtering for input fields plus full configuration validation before saving, loading or starting |

ColdPort is a general-purpose transport relay, not an HTTP/SOCKS proxy, VPN client, packet sniffer, firewall, NAT driver or reverse tunneling service.

## Architecture

```text
                      Incoming TCP / UDP
                              |
                      Local listening IP:port
                              |
                     +---------------------+
                     | Source IP denylist  |----> Ignore / drop
                     +----------+----------+
                                |
                     +----------v----------+
                     | Session admission   |----> Reject at limit
                     +----------+----------+
                                |
                     +----------v----------+
                     | Async rule worker   |
                     | TCP / UDP relay     |
                     +----------+----------+
                                |
                       Target host:port

        Worker snapshots and batched logs --> Qt GUI thread
```

Each active rule owns a dedicated Qt networking event loop. TCP uses `QTcpServer` and paired `QTcpSocket` instances; UDP uses `QUdpSocket` and maintains a session for each accepted source endpoint. There is no thread per client. Multiple rules can use multiple CPU cores, while a single rule is not sharded across cores. Statistics and source events are reported to the GUI approximately once per second.

The destination usually sees ColdPort's outbound socket address rather than the original client address. ColdPort records the incoming peer address it observes, but does not insert a PROXY protocol header or transparently preserve the client's source IP at the destination.

## Requirements

- Windows with a supported Qt 6 desktop kit (64-bit recommended).
- Qt **6.2 or newer**, with **Widgets** and **Network** modules. Qt 6.3+ enables the explicit TCP backlog request.
- CMake **3.21+** and a C++17 compiler compatible with the selected Qt kit (MSVC or MinGW-w64).
- Qt Creator is recommended but not required; Qt Test is optional for building regression tests.
- Python 3.9+ is needed only for the included TCP load-testing script.
- Windows PowerShell 5.1 and the Windows UPnP NAT components are needed only for automatic router mapping. PIA's official client and `piactl.exe` are needed only for optional PIA auto-port mode.

No third-party forwarding library or external VPN API is required for ordinary manual forwarding. The portable Qt networking code may be a basis for other platforms, but Linux/macOS builds and platform integration are not verified; Windows-specific integrations are not portable as-is.

## Build and installation

Download or clone the chosen edition's source repository and open its project root. A source build is required unless a separately published binary is available.

### Qt Creator

1. Open `CMakeLists.txt` in Qt Creator.
2. Select an installed Qt 6 desktop kit with Widgets and Network.
3. Configure the project and select the Release build configuration.
4. Build and run (`Ctrl+R`).

The `.ui` files in `forms/` are editable in Qt Designer. Do not mix MSVC and MinGW libraries or kits.

### Command line

From a terminal configured for your compiler and Qt kit, run:

```powershell
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
```

If CMake cannot find Qt, pass the actual kit installation path using `-DCMAKE_PREFIX_PATH="C:/Qt/6.x.x/msvc2022_64"` (replace this example with your installed version and compiler directory). For MSVC, use a matching Visual Studio developer terminal. Multi-configuration generators use `--config Release`; single-configuration generators use `CMAKE_BUILD_TYPE`.

Find `ColdPort.exe` in the build output (commonly `build/Release/ColdPort.exe` or `build/ColdPort.exe`). To stage a portable Windows distribution, copy the executable to a clean directory and run the matching kit's `windeployqt` there:

```powershell
New-Item -ItemType Directory -Force dist
Copy-Item build/Release/ColdPort.exe dist/
windeployqt --release dist/ColdPort.exe
Copy-Item LICENSE dist/
```

Adjust the executable path for your generator. Include the required compiler runtime and applicable Qt/third-party notices when distributing binaries. Test the distribution on a clean Windows system; `windeployqt` alone is not a guarantee of complete packaging.

## Quick start

For a safe local TCP test, run an echo service in one terminal:

```powershell
python tools/load_test.py echo --port 19090
```

Open ColdPort and create a rule with the following values:

| Setting | Value |
| --- | --- |
| Rule name | Local echo relay |
| VPN adapter mode | Off |
| Protocol | TCP |
| Listen IP | `127.0.0.1` |
| Listen port | `19091` |
| Target IP / host | `127.0.0.1` |
| Target port | `19090` |
| Log source IP addresses and ports | Enabled |

Save the rule, select it and click **Start**. Then run this in another terminal:

```powershell
python tools/load_test.py run --port 19091 --clients 1 --seconds 5
```

An echo response demonstrates the end-to-end forwarding path, rather than only testing whether the socket is open. Inspect the rule's counters and Activity log; stop the rule when finished.

### Choosing a listening address

| Address | Purpose |
| --- | --- |
| `127.0.0.1` / `::1` | Local-only access; recommended for initial testing |
| Specific assigned LAN/public address | Bind to that address instead of a wildcard |
| `0.0.0.0` | IPv4 wildcard; may expose the listener through every IPv4 interface |
| `::` | IPv6 wildcard; IPv4 behavior can depend on socket and OS configuration |
| VPN adapter mode | Resolve and bind to the selected adapter's usable address |

For UDP, create a separate UDP rule and use a real UDP service/client. A TCP echo server cannot test UDP. Never set the target to an endpoint that routes back to the same listener.

## VPN forwarding

ColdPort's primary VPN mode is **provider-independent**. It does not need VPN credentials, a particular VPN client or a provider API to bind to an available tunnel address and port.

```text
Remote client --> VPN public IP:public port --> VPN gateway
                       --> local tunnel IP:local port --> ColdPort --> target
```

1. Connect your VPN and configure or request incoming port forwarding through the provider/client or your own VPN gateway. Verify that inbound TCP and/or UDP is actually supported.
2. Create a rule, enable **VPN adapter mode**, and click **Refresh** if the interface list needs updating.
3. Select the actual tunnel adapter (not an unrelated Ethernet or Wi-Fi interface). ColdPort enumerates network adapters and does not authenticate whether an adapter belongs to a VPN.
4. Choose **VPN bind IP**. Automatic mode prefers a unique usable IPv4 address, or a unique eligible IPv6 address when no IPv4 is available. If ambiguous, select a specific address.
5. Leave the optional PIA auto-port checkbox off. Enter the local tunnel port that the VPN gateway forwards to, along with your desired destination host and port.
6. Start the rule. Test from another network using the VPN's public IP and public port. Public and local ports can differ if the VPN gateway translates them.

For example, if the VPN provider maps public TCP port `45123` to tunnel port `45123`, select the VPN adapter, enter listen port `45123`, and use target `127.0.0.1:8080` (assuming an authorized service is running there). Do not enter the provider's public IP as the local bind IP unless that address is actually assigned to your host.

### VPN behavior and provider compatibility

The generic mode is designed for network adapters exposed by WireGuard, OpenVPN, Wintun, TUN/TAP, PIA, Proton VPN, AirVPN, SoftEther and custom VPN deployments. These are potential compatibility targets, **not certified integrations**. No VPN provider is guaranteed to offer inbound forwarding.

While a VPN rule is armed, adapter/address availability is checked about once per second. Observed address loss stops the listener and sessions; when an eligible address returns, ColdPort attempts to rebind. It never deliberately falls back to a wildcard or a different adapter in VPN mode. Explicit address mode waits if that address disappears; if an adapter is recreated with a different identifier, reselect it. Rebinding closes existing sessions and resets per-run counters.

Binding to an interface address and checking adapter availability are **not a VPN kill switch**. Some VPNs keep virtual interfaces and addresses active after disconnection. Use VPN and host firewall controls to enforce the intended network boundary. Destination connections follow the operating system's routing policy; VPN listener selection does not force all outbound traffic through that VPN.

### Optional PIA automatic port synchronization

For Private Internet Access only, enable **Optional: automatically follow PIA assigned port** under VPN adapter mode. Enable Request Port Forwarding in the PIA client and connect to a region offering the feature. Select the appropriate IPv4 tunnel adapter. The optional monitor uses the official `piactl` utility to read connection state and assigned port without needing credentials.

```cmd
"C:\Program Files\Private Internet Access\piactl.exe" get connectionstate
"C:\Program Files\Private Internet Access\piactl.exe" get portforward
"C:\Program Files\Private Internet Access\piactl.exe" get vpnip
```

ColdPort checks the port periodically and rebinds when it changes. Default installation paths are detected; other providers use manual port selection. Optional PIA integration is IPv4-only, polling-based, and unaffiliated with PIA. See [VPN_TEST_PLAN.md](VPN_TEST_PLAN.md) and [PIA_TEST_PLAN.md](PIA_TEST_PLAN.md).

## Internet and router forwarding

For a non-VPN rule behind a compatible UPnP-enabled IPv4 router:

1. Configure a listener on the Windows LAN IPv4 or `0.0.0.0`, choose the local port and target, and start the rule.
2. Select the rule and open **Internet access…**. Select the correct LAN IP and choose an external WAN port.
3. Click **Check router**, then **Open external port (UPnP)** and confirm the operation.
4. If needed, copy the generated Windows Firewall command, review its executable, protocol, port, address and profile scope, and run it in an elevated PowerShell. ColdPort does not automatically modify the firewall.
5. From a separate network, test the actual service using the router's public IP and external port. A router mapping alone does not establish public reachability.

```text
Internet TCP :18080 --> Router WAN mapping --> Windows LAN :8080 --> Target :80
```

For example, on a separate Windows host, run `Test-NetConnection -ComputerName YOUR_PUBLIC_IP -Port 18080` after substituting your actual public address. This checks TCP connectivity only; test the real application protocol as well. For UDP, verify a valid datagram response using the application itself.

UPnP uses the Windows NAT UPnP COM API through an asynchronous PowerShell process. Known mapping conflicts are checked and ownership tags are used to avoid deleting unrelated mappings, but router updates are not atomic. A timeout may leave mapping state unknown; inspect the router before retrying. Mapping preferences are not a full inventory.

**Mappings are persistent and opt-in.** Stopping a rule, quitting ColdPort or deleting a rule does not automatically remove an existing router mapping. Explicitly remove the mapping from the Internet Access dialog (or router administration interface) and clean up manually created firewall rules when finished. Do this before editing/deleting rules or replacing them by import.

Direct public IP listening and manual router forwarding are also possible. CGNAT, double NAT, ISP filtering and unsupported gateways may prevent inbound access. There is no automatic CGNAT bypass, IPv6 pinhole automation, PCP/NAT-PMP or external port probing service. Router UPnP is not used for VPN rules.

## Source IP filtering

Each rule has an independent denylist, presented as a native `QListWidget`. Stop the rule, open **Edit**, and use **Ignored source IP addresses** to add one numeric IP or CIDR subnet at a time. Use Add/Enter, Ctrl/Shift multiple selection, Delete or **Remove selected**, and **Clear all** as needed.

| Example | Meaning |
| --- | --- |
| `192.168.1.50` | One IPv4 address |
| `10.0.0.0/24` | IPv4 subnet |
| `2001:db8::1` | One IPv6 address |
| `2001:db8::/32` | IPv6 subnet |

Up to 1,024 entries are allowed per rule. Duplicates are detected; equivalent IPv4-mapped IPv6 entries are handled. Hostnames, non-CIDR ranges and zone identifiers are not supported in the denylist. An empty list allows all source IPs.

Matching TCP sockets are closed without connecting to the target, and matching UDP datagrams are discarded before allocating a forwarding session. TCP handshakes may still complete because filtering occurs at application level. The Ignored counter records rejected TCP connections or dropped UDP datagrams. Stop/edit/start to apply changes; existing sessions will close. This is a denylist, not a substitute for firewall rules or authentication.

## Logging and monitoring

The Activity log can record source IP and port, local timestamps, rule name, TCP acceptance/cleanup, new UDP sessions, UDP expiry, ignored sources, capacity rejections and observed socket failures. Source logging is enabled by default and configurable per rule.

Illustrative output (documentation addresses):

```text
2026-12-08 12:00:00.123  VPN relay: TCP ACCEPTED source=203.0.113.42:52134
2026-12-08 12:00:01.151  VPN relay: TCP IGNORED source=192.0.2.50:52135
2026-12-08 12:00:02.012  UDP relay: UDP NEW SESSION source=198.51.100.18:53002
```

A TCP acceptance event means that the incoming connection passed the source filter and admission limit, not necessarily that the target accepted it. UDP accepted traffic is logged by session, not per packet. NAT and intermediary proxies may obscure the original source address. No reverse DNS resolution or payload logging is performed.

For high workloads, source events are batched with statistics and limited to 32 records per rule per reporting interval (normally one second), with excess events summarized. Independent error rate limiting also applies. Log delivery may be delayed or lost during shutdown/restart. The GUI retains approximately the latest 2,000 lines; **Save log…** exports the current log as UTF-8. There is no automatic persistent log rotation or lossless auditing. Handle exported IP addresses as potentially sensitive information.

The dashboard shows active sessions, cumulative upload/download bytes, traffic rate, ignored sources and failed/dropped counts. Byte counts describe application-level sends/queued writes, not confirmed remote delivery; OS-level losses and every failed handshake are not captured.

## Configuration and validation

| Setting | Allowed values / default |
| --- | --- |
| Rule name | Non-empty; UI maximum 100 characters |
| Protocol | TCP or UDP |
| Listen IP | Numeric IPv4/IPv6; default `127.0.0.1` |
| Listen port | 1–65535; default 8080 |
| Target IP / host | TCP: numeric unicast IP or valid ASCII DNS hostname; UDP: numeric unicast IP only |
| Target port | 1–65535; default 80 |
| UDP idle timeout | 5–3600 seconds; default 60 |
| Maximum sessions | 1–16,384 per rule; default 4,096 |
| TCP queue | 16–1,024 KiB per read/write queue; default 64 |
| Ignored sources | Up to 1,024 IP/CIDR entries; empty by default |
| Source logging | On by default |
| Auto-start | Off by default; starts when ColdPort launches, not when Windows boots |
| VPN mode | Off by default; manual port unless PIA auto mode selected |

Input fields use character validators for keyboard/paste input and semantic validation when saving or starting rules. Invalid ports, malformed IPv4/IPv6, URLs, embedded ports, invalid DNS labels, malformed CIDR prefixes and non-unicast destinations are rejected. Numeric IPv6 zone IDs are supported for endpoints where applicable, but not in ignored-source entries. TCP hostnames may use ASCII DNS/punycode labels. Partial valid-looking input is allowed during editing, but cannot be saved as an invalid completed configuration.

### Import and export

Rules persist through QSettings under `Rat431 development/ColdPort`. JSON export provides a portable backup, including VPN adapter IDs and filter settings. Imported adapter IDs may need updating on other computers. Import validates the complete file, replaces the existing rules after confirmation, and leaves imported rules stopped until started manually or auto-started at the next launch. The import file limit is 1 MiB and the rule limit is 256.

Example configuration (schema version 1):

```json
{
  "version": 1,
  "rules": [
    {
      "name": "Local echo relay",
      "protocol": "TCP",
      "listenAddress": "127.0.0.1",
      "listenPort": 19091,
      "targetHost": "127.0.0.1",
      "targetPort": 19090,
      "vpnAdapter": "",
      "vpnAddress": "",
      "piaAutoPort": false,
      "autoStart": false,
      "logSourceIp": true,
      "udpTimeout": 60,
      "maxSessions": 4096,
      "tcpBufferKiB": 64,
      "ignoredSources": []
    }
  ]
}
```

See `example-rules.json` for further examples. Older settings from `LocalTools/QtPortForwarderFull` are copied on first launch without overwriting existing ColdPort keys. The legacy `QPF-` UPnP mapping tag is retained. Existing firewall rules are not renamed or deleted; verify their executable paths after upgrading. Back up rules and remove obsolete mappings before migrating.

## Performance tuning

ColdPort is designed to handle concurrent workloads using asynchronous sockets, bounded queues and TCP backpressure rather than unbounded buffering or one thread per connection. Multiple active rules can distribute work across cores. UDP processing is batched, idle UDP sessions expire, and repeated source IP checks use a bounded cache.

| Example workload | Session ceiling | TCP queue per read/write queue |
| --- | ---: | ---: |
| Development / small service | 1,024 | 64 KiB |
| General high concurrency | 4,096 | 64 KiB |
| Many lightweight clients | 8,192 | 32 KiB |
| Large numbers of idle clients | 16,384 | 16–32 KiB |
| Fewer, high-bandwidth streams | 1,024 | 128–256 KiB |

These are experimental starting configurations, not measured performance recommendations or guaranteed capacities. Use a 64-bit Release build, begin with a small limit, and increase only after measuring memory, CPU, throughput and latency.

The approximate theoretical Qt TCP payload buffer ceiling per rule is:

```text
maximum sessions × TCP queue size × 4
```

For 4,096 sessions at 64 KiB per queue, this is 1 GiB; 16,384 sessions at the same queue size can reach 4 GiB. Allocation is demand-driven, but kernel socket buffers and connection metadata are additional. There is no global application-wide memory/session ceiling. Each TCP session requires two sockets and an outbound ephemeral port; UDP sessions also consume outbound sockets and ports. Actual capacity is affected by the destination, OS port range, TIME_WAIT, hardware and network conditions.

Qt 6.3+ requests a listen backlog of 4,096, subject to OS limits; Qt 6.2 uses the platform default. UDP can lose datagrams during overload. Starting/stopping workers involves synchronous coordination and closing thousands of sessions may briefly delay the GUI.

## Testing and benchmarking

### Automated tests

Install Qt Test and enable `BUILD_TESTING` (normally enabled by CTest), configure/build, then execute:

```powershell
cmake -S . -B build -DBUILD_TESTING=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
ctest --test-dir build -C Release -N
ctest --test-dir build -C Release --output-on-failure
```

If Qt Test is unavailable, the CMake project skips those targets. Verify that the tests are discovered rather than interpreting an empty test list as success.

| Test target | Coverage in the included test sources |
| --- | --- |
| `forwarder_tests` | TCP/UDP forwarding, validation, filtering, concurrent clients, worker restart, capacity and source logging |
| `ruledialog_tests` | Input validation, list controls, VPN settings and UI behavior |
| `internetdialog_tests` | Port validation and restrictions on mapping controls |
| `piamonitor_tests` | PIA output parsing, adapter resolution and configuration compatibility |

### TCP load test

Start the included echo server on `127.0.0.1:19090`, then start a ColdPort rule listening on `127.0.0.1:19091` and targeting the echo server. In a separate terminal, progressively run:

```powershell
python tools/load_test.py run --port 19091 --clients 128 --seconds 30
python tools/load_test.py run --port 19091 --clients 1024 --seconds 60
```

Increase the workload only after confirming stable results at lower levels. The script reports successful connections, failed clients, round trips, combined echo throughput and approximate p95 RTT. It is a TCP echo workload, not a comprehensive throughput suite. For meaningful network testing use separate authorized test machines, record Qt/compiler/OS versions and hardware, and monitor process memory, CPU and dropped/failed events. Test UDP separately with an appropriate UDP service and generator.

Only run load tests against your own systems or systems for which you have explicit permission. See the included VPN and PIA integration test plans for external reachability, reconnect, filtering and failure scenarios. Router integration and long-duration stability also need independent validation.

## Troubleshooting

| Problem | What to check |
| --- | --- |
| `QHostAddress` or `QTcpSocket` header not found | Install Qt Network for the selected kit; CMake must find/link `Qt6::Network`. Use `#include <QtNetwork/QHostAddress>` and reconfigure the build. |
| CMake cannot locate Qt6 | Select the correct Qt Creator kit or set `CMAKE_PREFIX_PATH`; do not mix compiler ABIs. |
| Missing Qt DLL or platform plugin | Deploy with the matching `windeployqt`; check `platforms/qwindows.dll` and the compiler runtime. |
| Address already in use | Another listener or edition may own the endpoint. Stop it or choose another address/port. |
| Waiting for VPN | Connect VPN, refresh/reselect the actual adapter, select an unambiguous bind IP and verify the forwarded port. |
| PIA has no valid port | Ensure the client is connected to a region with inbound forwarding and has assigned a numeric port. |
| Running but external access fails | Verify provider/router mapping, local address, firewall, ISP/CGNAT, destination service and actual protocol from a different network. |
| UPnP fails or times out | Check router UPnP support, LAN subnet and current mappings; verify state in the router before retrying. |
| UDP test fails but TCP works | Check UDP forwarding support and use a real UDP target and client; TCP checks cannot validate UDP. |
| High memory or rejected clients | Lower session/queue limits; inspect OS ports, socket buffers, CPU and destination capacity; test in Release mode. |
| No source log for every event | Check per-rule logging and suppression summaries; the event console is intentionally rate-limited. |

On Windows, `Get-NetTCPConnection -LocalPort 19091` and `Get-NetUDPEndpoint -LocalPort 19091` can help inspect local socket bindings. Replace the example port with your own. A running socket is not proof of Internet reachability.

## Security and limitations

- Use ColdPort only on networks and services you are authorized to administer. A forwarding rule can expose otherwise private services to untrusted clients.
- Use loopback or a specific bind address wherever possible, interface/port-scoped firewall policy and proper authentication/TLS in the destination service. ColdPort adds no application authentication or encryption; it can relay encrypted traffic but does not terminate TLS.
- A denylist does not protect against every unwanted client, resource exhaustion or denial-of-service condition. Do not expose administrative services or databases directly to the Internet without suitable access controls.
- VPN adapter monitoring is not instantaneous or a security boundary; configure your VPN kill switch/firewall. Router port mappings require explicit cleanup.
- UDP is best-effort; complete TCP half-close transparency is not guaranteed. Source addresses can be altered by NAT and proxies.
- There is currently no Windows Service mode, headless daemon, live denylist editing, per-client bandwidth limit, load balancing, automatic log rotation or lossless auditing.
- Qt compilation, actual Windows GUI rendering, live VPN/UPnP operation, maximum concurrency and production stability have not been independently verified for these source packages. Do not present configured limits as tested capacity.

## Project structure

```text
ColdPort/
├── CMakeLists.txt
├── LICENSE
├── README.md
├── example-rules.json
├── PIA_TEST_PLAN.md
├── VPN_TEST_PLAN.md
├── forms/
│   ├── mainwindow.ui
│   ├── ruledialog.ui
│   └── internetdialog.ui
├── src/
│   ├── main.cpp
│   ├── mainwindow.{h,cpp}
│   ├── ruledialog.{h,cpp}
│   ├── ruleconfig.{h,cpp}
│   ├── forwarder.{h,cpp}
│   ├── ruleworker.{h,cpp}
│   ├── vpnadapter.{h,cpp}
│   ├── piamonitor.{h,cpp}
│   └── internetdialog.{h,cpp}
├── tests/
│   ├── forwarder_tests.cpp
│   ├── ruledialog_tests.cpp
│   ├── internetdialog_tests.cpp
│   └── piamonitor_tests.cpp
└── tools/
    └── load_test.py
```

The Terminal Edition additionally includes `assets/terminal.qss`, `assets/theme.qrc`, embedded UI icons, `src/theme.{h,cpp}` and `THEME.md`. Source notices and adjacent `.license` files identify the project's MIT-licensed material.

## Roadmap

Potential future improvements (not currently implemented):

- Verified Windows CI builds and reproducible release packaging.
- Live connected-client table with per-source IP traffic statistics.
- Dynamic filtering without restarting listeners; source-IP connection/bandwidth limits.
- Persistent logging and rotation with configurable retention.
- Global resource budgets and multi-core sharding within individual rules.
- Windows Service/headless operation, destination failover and load balancing.
- Cross-platform build and integration testing.

## Contributing

Contributions, bug reports and performance measurements are welcome. Use the repository's issue tracker and pull requests. For bug reports, include the edition/version, operating system, Qt/compiler kit, reproduction steps and relevant sanitized logs. For networking changes, add regression tests and describe behavior under disconnects, overload and invalid input. Do not include real credentials, private configuration, sensitive IP logs or third-party traffic captures in public issues.

Keep the existing license and attribution notices in contributed source files. Report security issues privately to the maintainer through an available private reporting channel rather than posting exploitable details in public issues. No specific support SLA is promised.

## License

ColdPort is released under the [MIT License](LICENSE).

**Copyright (c) 2026 Rat431 development**

SPDX-License-Identifier: `MIT`

You may use, modify, distribute and sublicense ColdPort subject to the MIT license terms, including preservation of its copyright and permission notice in copies or substantial portions of the software. Qt and any separately distributed third-party components remain subject to their own licenses; the ColdPort MIT license does not replace those obligations.

ColdPort is an independent project. References to VPN clients, providers, Qt, Windows and other third-party products describe interoperability or development dependencies and do not imply endorsement or affiliation.

---

**ColdPort — developed by Rat431 development.**
