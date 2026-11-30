# Native MCP wire layer — staged for PS4

Status: **experimental, not connected, no production access**. The protocol and transport-neutral session client compile independently of the PS4 application.

## Scope and boundaries

- Native C JSON-RPC MCP message codec AND bounded session client under pc/native_mcp/. The code reuses the
  existing Garlic 1.21-backported chat/api_proto.h and api_proto.c.
- The app's existing GPU engine and QwopusFlash model files are unchanged.
- Nothing has been deployed or installed on PS4. This code is deliberately
  NOT in chat/, so build_chat.py does not compile or activate it yet.
- No network client, SSL connection, OAuth token, direct SSH, Sentinel_BS
  credential, privileged action or background daemon is present.
- The separate MODEL-ONLY baseline is not modified.

## Supported MCP operations

The wire layer builds and validates:
1. initialize (MCP protocol 2025-06-18)
2. notifications/initialized (transport should expect HTTP 202)
3. tools/list
4. tools/call for three explicit aliases:
   - sentinel_hosts_list -> hosts_list
   - sentinel_host_capabilities -> host_capabilities
   - sentinel_job_get -> job_get
5. A bounded JSON tool-role message to feed back to QwopusFlash.

It will **reject** host_exec, host_edit, host_git, host_script_run and any
other undeclared function, including if the remote server advertises it.
This is a client-side safety guard, NOT a substitute for server-side
authorization. For real access, Sentinel_BS Hub must independently enforce
allowed client identity, hosts, tools, and arguments.

The `McpClient` callback handles `initialize` → notification (HTTP 202) → `tools/list` → `tools/call` and accepts at most **8 model tool requests per turn**, rejecting wrong response IDs and HTTP status codes. The callback is **not a network implementation**; a future PS4 adapter must enforce authenticated HTTPS, TLS certificate checks, bounded IO and timeouts.

Input limits: 4 KiB arguments, 128 KiB MCP reply, bounded identifiers,
no duplicate/extra tool arguments, tool names allowlisted, JSON-RPC id
and protocol version checked, JSON-RPC errors denied.

## Local tests

This is native C intended to be compiled with the actual Garlic JSON
parser; from the repository root:

    cc -std=gnu11 -O1 -Wall -Wextra -Werror \
      -Ichat -Ipc/native_mcp \
      pc/native_mcp/mcp_wire.c tests/mcp_wire_test.c chat/api_proto.c \
      -lm -o mcp_wire_test
    ./mcp_wire_test
    cc -std=gnu11 -O1 -Wall -Wextra -Werror \
      -Ichat -Ipc/native_mcp \
      pc/native_mcp/mcp_wire.c pc/native_mcp/mcp_client.c \
      tests/mcp_client_test.c chat/api_proto.c \
      -lm -o mcp_client_test
    ./mcp_client_test

An independent offline check used a json-c-based parser shim and
ran **52 checks, 0 failed**, including denied write tools, malformed ids,
wrong response ids, errors, and oversized responses. This is NOT a claim
that the real Garlic parser, PS4 binary, TLS, OAuth or live MCP service
has passed. GitHub Actions run 45206418434: native wire 30/30 and client 22/22 PASS against the actual Garlic JSON parser.

Dell SentinelX returned online on 2026-11-23; PS4-targeted compilation of both standalone modules PASS with installed OpenOrbis and Zig:
- mcp_wire.o: 34,376 bytes, x86-64 ELF (machine=62)
- mcp_client.o: 13,264 bytes, x86-64 ELF (machine=62)

Compiler settings for reproduction: zig cc -target x86_64-freebsd-none -march=btver2 -O2 -fPIC -fno-stack-protector -fshort-wchar -nostdinc -isystem <OpenOrbis/PS4Toolchain/include> -Wall -Wextra -Werror -c -Ichat -Ipc/native_mcp pc/native_mcp/<source>.c -o <object>.o.

Objects were produced in D:\BlackServ_Coder\tmp_mcp_native\ps4 (outside the source tree). Both passed ELF signature and target-machine checks.

No full PS4 app link, install, inference, HTTPS/TLS handshake or live MCP connection has been tested. Native codec remains outside chat/ to prevent accidental activation against production Sentinel_BS.

## Next native integration work

1. MODEL PASS on physical PS4: clean Garlic 1.20 + existing QwopusFlash.
2. tool_calls generated and tool results consumed on physical PS4.
3. Choose PS4 system HTTP/SSL APIs after verifying transport and TLS
   certificate validation in the actual OpenOrbis build; do NOT bypass
   certificate verification or hardcode a shared master credential.
4. Native connector configurable by the owner, OFF by default, with
   revocable device-specific authorization and server-enforced read-only
   scopes. Begin with a TEST MCP Hub/agent, not production Sentinel_BS.
5. Implement bounded executor loop (max tool calls/turn, timeout/retry,
   cancellation, job_get polling), preserve clear audit and owner approval
   before any write operation. Then demonstrate an end-to-end result on PS4.

There is **no requirement for an always-on Dell** in the final
architecture: the native transport and tool loop must run on PS4.

## Relevant branches

- blackserv/garlic120-model-only: isolated model baseline for PS4 acceptance.
- blackserv/garlic120-toolcalls: 1.20 + 1.21 OpenAI tool call protocol.
- blackserv/sentinel-connector-spike: this experimental, isolated work.

Changes to Sentinel_BS production, Cloudflare Access settings, VM101/VM102,
Della system configuration and the PS4 were not performed.

## Experimental native SceHttp adapter (2026-11-24)

`pc/native_mcp/mcp_https.c` implements the McpPost callback using PS4 SceHttp.
It requires a caller-owned initialized HTTP context, owner-selected DNS hostname,
port 443 and fixed /mcp route. It requests server, hostname, CA and certificate
validity verification plus SNI, explicitly disables redirects and checks that
setting, requests bounded DNS/connect/send/read timeouts and checks a monotonic
deadline between blocking operations. The deadline is not a hard asynchronous
cancellation guarantee. Only HTTP 200 and empty HTTP 202 are accepted. Responses
are capped at the wire size limit; request/connection/template objects are freed
on all paths. Optional bearer credentials must be supplied by the owner-side
caller, never by the model. No real token, endpoint, login, or production action
is included. Stateless JSON MCP only; SSE and session IDs are not supported.

OpenOrbis Http.h has incomplete declarations of the redirect, receive timeout,
and resolve retry functions. The adapter explicitly declares the signatures
cross-checked against shadPS4 network/http.h blob
82d692af981f5fa89a29fdd73c3512bae66182d6. Emulator declarations are supporting
evidence, not proof of actual PS4 firmware behavior.

Verified on Dell: PS4-targeted OpenOrbis/Zig compile with -Wall -Wextra -Werror
PASS (mcp_https.o 19,096 bytes); host mock-SceHttp policy and cleanup test PASS
(invalid endpoints/header injection, TLS configuration failure, redirect
configuration failure, 302, send/read failure, exact and oversized response,
202 notification). Mock checks do not verify real TLS or timing.

The adapter remains outside chat/ and is NOT enabled. Remaining acceptance gates:
actual PS4 SSL/HTTP context lifecycle, native inference/tool loop, physical PS4
positive and negative certificate/hostname tests with a dedicated test service,
server-enforced read-only client authorization, owner pairing, cancellation and
full app link/package. Do not use real Sentinel_BS credentials until these pass.

## On-console inference integration and isolated diagnostic package (2026-11-24)

The bounded C agent in pc/native_mcp/mcp_agent.c constructs OpenAI-style
requests with the discovered read-only MCP tool schemas, consumes one complete
assistant tool call, obtains a result from McpClient, feeds the result into the
same model, and repeats (maximum eight calls, bounded history, cancel check
between operations). Truncated responses, unexpected tools and failures stop
without dispatching further tools. No DLL/desktop process or LAN API client
is required for this control loop.

chat/api_run.inc now also supports a purely local in-memory completion; the
original socket path remains unchanged for normal builds. The experimental
chat/mcp_console.inc binds that callback to the actual Garlic GPU model on the
main thread. It exposes only a local mock diagnostic: enter /mcp-test on the
console keyboard, and the model must call the mock hosts_list tool and return
mock-ps4. The mock does not contact Sentinel_BS or any network. PASS requires
exactly one dispatched call and the returned host marker in the answer.

Build: python build_chat.py --mcp-experimental
- Dedicated app title: BlackServ Coder MCP Test, PSAI00003; no overwrite of
  the PSAI00001 baseline. Upload/full/4b flags are rejected for this build.
- Reuses existing QwopusFlash external weights; no new model conversion.
- New dedicated log and test key paths; API start-up setting is separate.
- Full PS4 link and PKG generation PASS on Dell with OpenOrbis/Zig.
- Local file: build/mcp_experimental/IV0000-PSAI00003_00-PS4LOCALAICHAT03.pkg
- 41,156,608 bytes; SHA256 B73AA01D26B636251503C3B78B434B2F974F4949A084A2821A8B8053D6D662B8.
- Installer checksum dry run PASS, NO install request sent.
- Local real Garlic parser: MCP wire 30/30, client 22/22, agent 5/5;
  HTTPS mock policy PASS; API generation regression incl. local capture,
  stream denial, malformed request and cancellation 329/329 PASS.

Physical acceptance is BLOCKED: baseline PS4 /health was OK, but Remote PKG
Installer /api/v2/system timed out; storage capacity is unverified. Do not
bypass the installer capacity gate. Owner needs to confirm free storage,
open the installer or install the separate PKG, then launch the test title.
Check the baseline is preserved; run /mcp-test and capture its diagnostic log.
No app was installed and no real SSL/TLS connection was attempted.

Live Sentinel_BS authorization gate: read-only source review of main
(public_auth.py blob c2ded1551d9429a2144c767be53cbf994ec28fbb and mcp_server.py
blob 6b99d1125120a59a7db02c7416228d6969249e71) shows proxy JWT verification
and a general registered toolset including mutation tools. These files do
not demonstrate separate per-console identity/tool/host restrictions.
Do not provide the console an existing broad Cloudflare credential. A
restricted test service and verified server-side identity policy are needed
before real connection. Native SceHttp adapter is linked but not invoked by
the local diagnostic; context initialization, TLS on hardware, real test
MCP service, owner pairing and authenticated tool loop remain unverified.

## Physical acceptance and TLS probe (2026-11-30)

- Physical non-Pro PS4 firmware 10.01, title PSAI00003 from 35b0d6e: native /mcp-test PASS; exactly one tool dispatch, mock-ps4 returned; log at 425.848 s. Coding and API tool-result round trip also PASS. This is local mock acceptance, not a live MCP connection.
- Existing worktree had 39 untracked timestamped .bak files only. Moved, not deleted, to D:\BlackServ_Coder\backups\sentinel-spike-35b0d6e-untracked, verifying each SHA-256 after the move; tracked source unchanged by cleanup.
- New explicit build target python build_chat.py --mcp-tls-probe: separate PSAI00004 title BlackServ Coder TLS Test, external weights, separate log/API-toggle/test-input paths, no automatic upload. Preserves the installed baseline and previous diagnostic. Only /mcp-tls-test invokes outbound network probe; no credentials, no production modifications or tool calls. Reuses the HTTPS adapter with verification options enabled and redirects disabled. The probe initializes its own net pool/SSL/HTTP contexts, releases them, and reports transport/status/certificate detail without logging response bodies.
- Five cases: badssl.com valid TLS control; mcp.blackserv.eu must deny unauthenticated ping (401/403/302); wrong.host.badssl.com, expired.badssl.com, self-signed.badssl.com must produce explicit matching certificate error. Generic timeout or ambiguous TLS failure does not count as PASS. No disabling verification or accepting insecure callbacks.
- API signatures/pool lifecycle checked against installed OpenOrbis samples/net_http/net_http/main.c, flatz/ps4_remote_pkg_installer/http.c, shadPS4 network/http.h blob 82d692af981f5fa89a29fdd73c3512bae66182d6 and http_error.h blob 49cc89766f4a933e1bf2ec3176ebe49857e90728. Emulator declarations and examples are not proof of physical 10.01 behavior. Certificate detail semantics and module initialization remain hardware gates.
- Dell credential-free HTTPS preflight with real certificate validation: valid control POST /mcp HTTP 404; production endpoint POST /mcp HTTP 403; hostname mismatch, expired cert and self-signed cert each independently rejected. This does not prove PS4 TLS acceptance.
- Host regression: wire 30/30, client 22/22, agent 5/5, API generation 329/329, HTTPS mock policy/cleanup and credential-free trace cases PASS. Python build script compiles; OpenOrbis/Zig full app link and PKG generation PASS. Existing PSAI00003 artifact SHA-256 unchanged.
- TLS artifact build/mcp_tls_probe/IV0000-PSAI00004_00-PS4LOCALAICHAT04.pkg: 41156608 bytes; SHA-256 d2716b45378cbcb24fc4f768dcc6d8916ba98bd913d8727c144a2e5c8c42f76a.
- Physical PS4 FTP inventory confirms PSAI00001 and PSAI00003 preserved, PSAI00004 absent before staging. Next: stage by verified FTP, install only the new TLS test package from HDD, launch, wait for QwopusFlash readiness, run /mcp-tls-test and inspect /data/ps4ai_log_mcp_tls.txt. Run /mcp-test again to verify local tool loop in the new build.
- Sentinel_BS source review: public_auth.py c2ded1551d9429a2144c767be53cbf994ec28fbb verifies proxy JWT but does not establish PS4-specific tool/host authorization; mcp_server.py 6b99d1125120a59a7db02c7416228d6969249e71 exposes all ten tools. Do not use broad credentials or alter live auth. Physical TLS acceptance and separately scoped server identity/tool authorization are prerequisites for authenticated live MCP.

### TLS package staged on physical PS4

- Source/build commit 34bd9040de419068270ae86a303e08e987fc4070. FTP upload completed with 226. Independent FTP read-back SHA-256 d2716b45378cbcb24fc4f768dcc6d8916ba98bd913d8727c144a2e5c8c42f76a matches the verified 41156608-byte local package.
- Exact PS4 path: /data/pkg/BlackServ-Coder-TLS-Test-34bd904.pkg. PSAI00001 and PSAI00003 were present; PSAI00004 was absent immediately before staging.
- BLOCKED on physical console UI: install only this new package via GoldHEN Package Installer HDD, close the old app, launch BlackServ Coder TLS Test, wait for model readiness and submit /mcp-tls-test. Read /data/ps4ai_log_mcp_tls.txt via FTP. Do not mark hardware TLS PASS before all five cases and cleanup PASS; no credentials or production changes. If a certificate or runtime error occurs, preserve and diagnose the log before retrying. Then /mcp-test regression on the new title.

### Physical TLS app installation acceptance

- Owner installed and launched PSAI00004. Independent FTP /user/app confirms PSAI00001, PSAI00003, PSAI00004 and RPIN00001 present; separate installation PASS.
- Fresh /data/ps4ai_log_mcp_tls.txt confirms firmware 10.01, non-Pro PS4, external QwopusFlash q4s path and GPU self-test OK at 2.018 s. Model readiness and TLS results not yet verified at this checkpoint.
- Sentinel_BS connector read-only hosts_list returned 7/7 online. This verifies the existing ChatGPT connector, not connectivity from PS4.
- Follow-up live FTP log confirms language model ready at 79.027 s, context 16384, GPU 4119/4512 MiB before voice setup. MODEL BOOT PASS. Voice/ASR unavailable; approximately 40 MiB system RAM free after startup. API off. TLS test requires explicit /mcp-tls-test in console UI; no TLS PASS claimed.

### Physical TLS failure and targeted stage tracing

- PSAI00004 native /mcp-tls-test at 135.613 s: all five cases failed in about 78 ms total, each send=0, HTTP=0, ssl_query=-1; cleanup=1. Init of network/SSL/HTTP pools succeeded (all cases reached). Failure is before send, not proof of a certificate or remote-auth failure. The previous trace failed to identify the exact configuration function.
- No speculative relaxation of TLS, certificate checks, retry or redirect settings. Added first-failing stage name and exact SDK return code to probe trace, with fail-closed behavior preserved. Host mock tests assert correct stage/error for TLS flag failure and redirect verification failure; HTTPS tests and wire 30/30, client 22/22, agent 5/5, API 329/329 regression PASS. OpenOrbis/Zig build PASS.
- New separate diagnostic title PSAI00005 BlackServ Coder TLS Trace, separate log/key/API-toggle paths. Build artifact build/mcp_tls_trace/IV0000-PSAI00005_00-PS4LOCALAICHAT05.pkg 41156608 bytes SHA-256 3795a032ec55ff24cd9ef9f28cb234c1adf5defaf8fbbdefa100b620370a018c. Preserve all existing titles and previous packages.
- Next: FTP-stage and verify this artifact; install only PSAI00005, launch, then run /mcp-tls-test. Read /data/ps4ai_log_mcp_tls_trace.txt. Root cause and real TLS remain UNVERIFIED until hardware returns stage/SDK error. Do not give PS4 production credentials.
- FTP_STAGE_PASS: /data/pkg/BlackServ-Coder-TLS-Trace-5b08ec8.pkg, SHA-256 read back from PS4 3795a032ec55ff24cd9ef9f28cb234c1adf5defaf8fbbdefa100b620370a018c. All three prior titles preserved; PSAI00005 absent before staging. BLOCKED on installation and explicit console test.

### Physical PS4 TLS Trace result and DNS retry fix

- PSAI00005 installed, model ready at 79.227 s. Native test all 5 cases FAIL before send, identical stage=resolve_retry, stage_rc=0x804311FE, cleanup=1. TLS flags and redirect configuration accepted. Error code is SCE_HTTP_ERROR_INVALID_VALUE (PS4 Developer Wiki NW table and shadPS4 http_error.h); physical 10.01 rejects retry=0, despite emulator implementation permitting zero.
- Minimal correction: request one DNS retry rather than zero; keep 3 s IO timeouts, existing deadline, certificate policy and no redirect/replay. Acceptance of value 1 remains a hardware test, not yet proven.
- Host mock now asserts retry=1. HTTPS mock, wire 30/30, client 22/22, agent 5/5, API 329/329 PASS. Full PS4 compilation and packaging PASS.
- Separate diagnostic title PSAI00006 BlackServ Coder TLS Retry automatically runs the credential-free TLS test after model initialization, with manual rerun still available. No inbound API automatically enabled by this change; previous titles remain untouched. New artifact build/mcp_tls_retry/IV0000-PSAI00006_00-PS4LOCALAICHAT06.pkg, 41156608 bytes, SHA-256 36c754d28ae07984aea92e418f32847796323d927274cbefd14974d7c62df742.
- Next: stage verified FTP, install and launch only PSAI00006; read /data/ps4ai_log_mcp_tls_retry.txt after startup. Physical TLS and scoped real MCP authentication remain unverified. No production credentials or changes.
- FTP_STAGE_PASS: /data/pkg/BlackServ-Coder-TLS-Retry-5c72350.pkg, read-back SHA-256 36c754d28ae07984aea92e418f32847796323d927274cbefd14974d7c62df742. Prior titles preserved, PSAI00006 absent before staging. BLOCKED on console installation and launch only; test auto-runs after model startup.

### Physical TLS transport acceptance and diagnostic classifier correction

- PSAI00006 installed and automatically executed the five credential-free cases on firmware 10.01. DNS retry=1 accepted. All five reached the HTTP send stage. Physical log /data/ps4ai_log_mcp_tls_retry.txt at 78.616--79.642 s: valid badssl.com HTTP 404; mcp.blackserv.eu HTTP 401 (no credentials, access denied); wrong.host.badssl.com send 0x8095F00B/detail 0x04; expired.badssl.com send 0x8095F00D/detail 0x08; self-signed.badssl.com send 0x8095F00C/detail 0x20. All three negative cases have HTTP 0, ssl_query=0, ssl_error=0x8095F00A. Context cleanup=1.
- Native SSL errors confirmed against https://www.psdevwiki.com/ps4/CE: INVALID_CERT 0x8095F00A, CN_CHECK 0x8095F00B, UNKNOWN_CA 0x8095F00C, NOT_AFTER_CHECK 0x8095F00D. The old probe displayed 2/5 because its predicate only recognized the generic HTTPS certificate code 0x80435060. Physical transport and these five test scenarios PASS by direct log evidence. This is not a comprehensive TLS security audit, nor authenticated MCP acceptance.
- Extracted test-only probe classification to mcp_https_probe_pass, recognizing exact native send/SSL/detail combinations while preserving generic supported certificate errors. No changes to certificate enforcement, actual HTTP transport or authentication. Regression replays the recorded physical codes: 5/5 PASS; rejects wrong detail, positive HTTP, failed SSL query, missing certificate error, timeout and no-send cases.
- HTTPS tests PASS; wire 30/30, client 22/22, agent 5/5, API 329/329 PASS. PS4 full build verified in separate directory build/mcp_tls_classifier_verify; SHA-256 4effb87c56d9c63224e176be739917191f06595dc23d6dc1829a181cdcdceffd. Original installed PSAI00006 artifact remains SHA-256 36c754d28ae07984aea92e418f32847796323d927274cbefd14974d7c62df742. Verification artifact has same title ID and is not staged/installed. Avoid unnecessary console reinstall solely to change the displayed diagnostic label. Include corrected classifier in next integration build.
- Next gate: authenticated read-only MCP with independently scoped PS4 identity and server-side tool/host authorization. Never provision existing broad credentials to PS4; no live credentials or server changes performed.

### PS4-only ownership and scoped transport contract

- Owner explicitly assigned PS4-LLM to this chat and all Sentinel_BS Hub/Windows/onboarding development to the other chat. Do not modify, merge, or deploy Sentinel_BS here. The other chat must reconcile its work with the actual live Hub base, previously observed 565afc3, and decide the final compatible endpoint contract.
- Candidate contract from the isolated Sentinel_BS design: exact mcp.blackserv.eu:443/ps4/mcp, token ps4_ followed by 43 base64url characters, initial tool hosts_list only. Client authenticated transport now requires that exact DNS name and token shape, and always uses /ps4/mcp. No missing-token, OAuth-token, alternate-host or admin /mcp fallback. Credential-free TLS diagnostic still uses /mcp without auth. Full verification/redirect policy unchanged.
- Host regression: wire 30/30, client 22/22, agent 5/5, API 329/329; HTTPS mocks including credential format, alternate host and missing token rejection before send PASS. PS4 full build verification PASS, separate build/mcp_ps4_route_verify, 41156608 bytes SHA256 d4bc0dd049d1dd779996bb7fbbc5352ddfd55342ab4092848b8b2df2f1811f4a. Not staged or installed; existing physical TLS diagnostic preserved.
- This is the client transport layer only. Native authenticated console dispatch and secure token entry are not yet implemented or hardware tested. No production credential was generated, read or sent; no Sentinel_BS changes in this PS4-only step.
