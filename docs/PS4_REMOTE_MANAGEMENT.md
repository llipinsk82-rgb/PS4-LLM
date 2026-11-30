# PS4 remote installation — setup and safeguards

## Current state (2026-11-23)
- Remote PKG Installer NextGen v0.0.10 is running on PS4, LAN port 12800, 192.168.1.120.
- Dell read-only API queries system, storage, jobs and logs returned HTTP 200.
- Installer has 0 install jobs and is awaiting commands.
- Dashboard shows 0 B available. Its API returns total 0 bytes and free 7357090675977879552 bytes. These are impossible values, likely a statvfs compatibility problem; they do not prove that PS4 storage is full.
- Verify actual free capacity independently in PS4 Settings > Storage before remote installation.
- BinLoader port 9090 was not accessed.

## PC client
Run from the repository root:

    python pc/ps4_remote_install.py status
    python pc/ps4_remote_install.py install --pkg PATH_TO_SMALL_APP.pkg --sha256 EXPECTED_SHA

Second command is a dry-run: verifies the PKG checksum without requesting installation. An actual install requires --execute and remains blocked while storage readings are invalid; do not bypass this before verifying real free space.

After owner verification of the current PS4 Storage screen, pass --confirmed-free-gb with the displayed free GB rounded down, only when the API is invalid. The default still refuses invalid capacity; reliable API values always take precedence. At least 1 GB and twice the package size are required. The downloader needs to reach the Dell single-PKG HTTP server on the LAN. Any firewall changes require separate review.

## Remote control is separate
Remote PKG Installer cannot control the PS4 interface. To view/control the screen, pair Chiaki-ng with PS4 via Settings > Remote Play Connection Settings > Add Device.
Chiaki is installed on Dell at D:\BlackServ_Coder\tools\chiaki-ng\chiaki-ng-Win\chiaki.exe.
Pairing data must remain local and out of Git/logs. SentinelX executes as the Windows service account (DELL$), not in the user's interactive desktop session, and by itself cannot view or control the Chiaki GUI.

## 2026-11-30: physical PS4 MCP diagnostic installation handoff

- Console 192.168.1.120; Dell 192.168.1.108; Remote PKG Installer NextGen 0.0.10.
- Owner storage screenshot confirms 373.8 GB free; installer storage API is unreliable (0/0).
- FTP /user/app lists PSAI00001 (existing Garlic) and RPIN00001; PSAI00003 is absent. Preserve PSAI00001 and external model weights.
- Diagnostic build is from blackserv/sentinel-connector-spike at 35b0d6e6535b522aae884da60bf032f6b0b41877. Dell file build/mcp_experimental/IV0000-PSAI00003_00-PS4LOCALAICHAT03.pkg, 41156608 bytes, SHA-256 b73aa01d26b636251503c3b78b434b2f974f4949a084a2821a8b8053d6d662b8.
- Remote HTTP install FAIL: POST /api/v2/install returned HTTP 500, job 1 failed before BGFT registration, 0 bytes transferred. Console logs: sceHttpSendRequest 0x80431068, unable to download pkg header from http://192.168.1.108:18080/garlic.pkg. Exact network-level cause remains unverified; no firewall changes made.
- Alternate FTP staging PASS: /data/pkg/BlackServ-Coder-MCP-Test-35b0d6e.pkg. FTP returned 226; SHA-256 read back from PS4 exactly matches the local artifact. No other files overwritten.
- NEXT: via Chiaki/console GoldHEN Package Installer, select HDD source and install only BlackServ-Coder-MCP-Test-35b0d6e.pkg (not Install All). Confirm PSAI00003 exists alongside PSAI00001, then launch diagnostic and execute /mcp-test. Installation and live model/MCP acceptance remain unverified.
- Do not rebuild, re-quantize, remove the working Garlic app, change firmware, expose services or grant production MCP credentials for this diagnostic.

### Installation recovery and acceptance update

- HDD install initially failed with CE-38603-0 (Cannot download). Owner retried after instructions to cancel/delete the conflicting failed download and reported successful installation. Exact internal BGFT cause not independently verified.
- Independent FTP /user/app listing confirms PSAI00001, RPIN00001 and newly installed PSAI00003 on 2026-11-30. Installation PASS; original title preserved.
- Owner launched diagnostic and reports model loading. Inference/tool test pending. Next: wait for readiness, run /mcp-test on console, verify exactly one mock tool invocation and mock-ps4 response in the diagnostic log. No production MCP connection or credentials.

### Physical PS4 model and API tool-call acceptance

- Diagnostic PSAI00003 boots on firmware 10.01, non-Pro PS4. GPU self-test OK; QwopusFlash external weights confirmed by diagnostic log; language model ready at 79.316 s, context 16384. Voice/ASR unavailable; system RAM free about 40 MiB. MTP file path logged but acceleration not independently verified.
- LAN API enabled at 192.168.1.120:8080. GET /health returned ok, idle; GET /v1/models returned Qwen3.5-9B (API alias) with context_length 16384.
- Coding smoke PASS: actual model returned correct Python add(a,b) function in 2.64 s; 43 generated tokens, console 20.9 tokens/s.
- API tool call PASS: model emitted one sentinel_hosts_list function call with arguments {}, finish_reason tool_calls. External Dell harness supplied synthetic result containing unpredictable marker mock-ps4-9b5f3656. Model returned exact marker without further calls; API_TOOL_RESULT_PASS. Console log corroborates one tool call and subsequent normal stop.
- This was an API round-trip driven by Dell with a synthetic tool, not the native autonomous MCP diagnostic. No live Sentinel_BS call, credentials or server changes. Native /mcp-test marker absent in current log. Next: submit /mcp-test as console chat text and verify diagnostic PASS with exactly one call; then plan scoped, authenticated live integration. Do not mark full MCP integration DONE.

### Native on-console MCP diagnostic acceptance (2026-11-30)

- Owner submitted /mcp-test in PSAI00003; screen showed MCP diagnostic PASS (local mock, no network) and mock-ps4.
- Independent FTP log /data/ps4ai_log_mcp_test.txt confirms at 416.300 s user input (9 bytes), 421.074 s exactly one tool call, 425.831 s normal stop with zero further calls, 425.848 s mcp diagnostic PASS; tool calls=1. Total diagnostic about 9.55 s.
- Native model -> tool dispatch -> synthetic result -> final answer PASS on physical PS4, without Dell executing the tool. This supersedes the pending native diagnostic status above.
- Still unverified: physical TLS handshake, authenticated MCP transport and real server-side read-only authorization. No live Sentinel_BS connection yet; do not reuse broad credentials. Next gate: inspect actual server auth and protocol, then test scoped identity and restricted endpoint before granting any access.
