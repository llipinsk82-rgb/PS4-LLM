# PS4 Baikal B1 — Linux GPU + local AI evidence (2026-12-01)

## Device / stack (verified live)

- PS4 Slim, Sony Baikal B1 (PCI `104d:90d7`); GPU AMD Liverpool/Starsha2 `1002:9923`.
- Existing Arch Linux, kernel `7.3.3-Strawberry-General-ThinLTO+`. SSH as user `black`.
- Kernel driver `amdgpu`, DRM devices `/dev/dri/card0` and `/dev/dri/renderD128`.
- PS4-specific Mesa **26.2.5** in `/opt/ps4-mesa`; OpenGL 4.6, Vulkan 1.3.354, `RADV LIVERPOOL`.
- Initially GPU diagnostics failed because `libxcb-keysyms.so.1` and `libbsd.so.0` were missing. After installing `xcb-util-keysyms`, `libbsd`, `vulkan-tools`, headless `eglinfo` and `vulkaninfo` passed.
- llama.cpp Vulkan build from source, Git HEAD `e5cd6e34ba1070a3e39c49d2388d7f188ef4fe35`.
- PS4 API host `192.168.1.122` (DHCP; do not assume permanent), default test service 3B on TCP 8080 with UFW restricted to the Dell `192.168.1.108`.
- RAM `6.7 GiB`; PS4 image filesystem `16 GiB`. GPU reported `6 GiB` addressable UMA/GTT, **not dedicated VRAM**. One GiB dedicated VRAM reported by sysfs.

## Repeatable GPU benchmarks

`llama-bench` on PS4, Q4_K_M, `-ngl 99` (tokens/s):

| Model | Model size | pp128 | tg64 |
|---|---:|---:|---:|
| Qwen2.5 0.5B | 462.96 MiB | 666.37 | 68.10 |
| Qwen2.5 Coder 3B | 1.95 GiB | 121.88 | 10.77 |
| Qwen2.5 Coder 7B | 4.36 GiB | 27.55 | 3.94 |
| **Qwen3.5 4B** | **2.58 GiB** | **39.57** | **4.85** |

The measured numbers are model-specific and were not run as a systematic quality benchmark.

## Qwen3.5 4B installation and tests

- Source GGUF: `SoAIHQ/Qwen3.5-4B-GGUF`, file `Qwen3.5-4B-Q4_K_M.gguf`, `2783447136` bytes.
- **Full SHA256 VERIFIED:** `2ebe6eb67cb92adeffc7073c48dd4e3baf79465ac650793dc751cad2b29cf219`.
- PS4 local file: `/home/black/llama.cpp/models/Qwen3.5-4B-Q4_K_M.gguf`.
- Start a separate local test server with PS4 Vulkan and `--jinja` to get structured OpenAI-compatible `tool_calls`. One verified `get_gpu_temperature(host="ps4-home")` response used an actual `tool_calls` field; the **tool itself was not executed**.
- Generated strict-ASCII IPv4 validation code: **16/16 tests PASS** in a separate Python evaluation environment; 3B's earlier output incorrectly accepted Unicode digits.
- Generated range-collapsing Python code with de-duplication: **8/8 tests PASS** in a separate Python evaluation environment; prior 3B implementation failed duplicate cases.
- Performance during the tool call: about 4.73 t/s; Qwen3.5 4B is slower than 3B despite better results on these small tests.
- The `--jinja` 4B test service was initially run under a transient user systemd unit bound to `127.0.0.1:8081`. Its activity is **not** persistent across cold starts; check live runtime before assuming it is running.

## Run commands

```bash
/opt/ps4-mesa/bin/ps4-mesa-run /home/black/llama.cpp/build/bin/llama-cli --list-devices

/opt/ps4-mesa/bin/ps4-mesa-run /home/black/llama.cpp/build/bin/llama-bench \
  -m /home/black/llama.cpp/models/Qwen3.5-4B-Q4_K_M.gguf -ngl 99 -p 128 -n 64 -r 1

# local-only, nonpersistent test server
systemd-run --user --unit=blackserv-qwen35-test --collect \
  /opt/ps4-mesa/bin/ps4-mesa-run /home/black/llama.cpp/build/bin/llama-server \
  -m /home/black/llama.cpp/models/Qwen3.5-4B-Q4_K_M.gguf \
  --jinja -ngl 99 -c 2048 -np 1 --host 127.0.0.1 --port 8081 --no-webui
```

For Qwen3.5 non-thinking responses set `"chat_template_kwargs":{"enable_thinking":false}` per request.

## Important unresolved items

- Full current root filesystem backup and verified restoration to replacement 1 TB HDD **NOT DONE**. Older Nov 22 backup predates current working GPU and llama.cpp setup.
- Existing 3B UI on `192.168.1.122:8080` should not be assumed to have switched to 4B. Avoid stopping active server without a tested rollback.
- Cold-boot Linux/GoldHEN payload reliability and complete hardware stability still unverified.
- Disk free after adding 4B model: approximately `1.8 GiB` (89% used), so do not download further large models to the 16 GiB Linux image.

## Additional validated tests and backup status (late 2026-12-01)

- Qwen3.5 4B structured OpenAI `tool_calls`: **PASS** with `--jinja`, including correct function name and arguments. A subsequent simulated tool-result round trip returned exactly `MOCK: 58.2 C` (**PASS**). This was explicitly a mock, **not a temperature reading**.
- Qwen3.5 4B Polish arithmetic, *non-thinking*: **FAIL** on one trial (returned `4800` where the correct answer was `3900`). A thinking-enabled retry internally reached the right arithmetic but exceeded `max_tokens:480` without producing a user-visible final answer (`finish_reason:length`); mark final-answer test **FAIL / truncated**, not PASS.
- Qwen3.5 4B works best in the verified small code and tool-calling examples, but is **not validated as a reliable autonomous agent**. Speed is approx. 4.85 token/s, so long reasoning is costly on this PS4.
- DELL: `D:\PS4_Linux_BaikalB1\backup_20261201_stage\Qwen3.5-4B-Q4_K_M.gguf` was copied and independently SHA256-verified against the PS4 original. `ps4-mesa` (206 MiB) and `system-config/{environment,00-ps4-mesa.conf,20-ps4-gpu.conf}` were also copied. The full current OS/rootfs and end-to-end restore have **not** been verified.

### Further validation and staged backup inventory

- Second non-thinking Polish CPU arithmetic trial with step-by-step output also **FAIL**: returned `2100` instead of `3900`.
- Transient Qwen3.5 4B local test service stopped after tests to release shared RAM. Default 3B API remained on port 8080 and returned `{"status":"ok"}` afterward.
- DELL staging directory: `D:\PS4_Linux_BaikalB1\backup_20261201_stage`:
  - Complete copied `llama.cpp` directory with Git HEAD `e5cd6e34ba1070a3e39c49d2388d7f188ef4fe35` verified on the DELL.
  - Standalone `Qwen3.5-4B-Q4_K_M.gguf` and duplicate `llama.cpp/models/Qwen3.5-4B-Q4_K_M.gguf`, **both copies SHA256 MATCH** source.
  - Copied `ps4-mesa`; sample shared library `libvulkan_radeon.so` SHA256 `932f5d02f04542204984fcc77f37bd0f622577ec6b53f85b2fd7d58a0dbf5fa5` matches source.
  - Copied `/etc/environment`, `/etc/ld.so.conf.d/00-ps4-mesa.conf`, and `/etc/X11/xorg.conf.d/20-ps4-gpu.conf`.
  - **Not a complete bootable OS/rootfs backup.** No cold-start or HDD migration restore test.
- Current PS4 root filesystem: `16G` size, `14G` used, `1.8G` free (89%). No additional large GGUF downloads without expanding storage or preserving/deleting data safely.
