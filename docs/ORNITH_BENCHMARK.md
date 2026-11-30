# Ornith A/B benchmark
Base: dec4c663baa6719ce6ceb143b4a7ce35e407b0f1 (Garlic 1.20 + API).
Candidate: officialmobai/station-9b@cf71f2a8804580f4034b2057e0438e126c22238b.
Publisher identifies it as ornith-ai/Ornith-1.5-9B; MIT model license.
Source: https://huggingface.co/officialmobai/station-9b/tree/cf71f2a8804580f4034b2057e0438e126c22238b

## Evidence
Both downloaded indices match the existing Qwopus indices byte-for-byte outside the 128-byte path field.
All four source files verified against publisher SHA-256.
Weights:
- ornith-1.5-9b-q4s.bin 4641752088 bytes, a0a1bbdf92c87b6afd38da249e0a2b52f822b9e8c4230e90253849037cbe30fc
- ornith-1.5-9b-mtp.bin 212420608 bytes, e050b25f248fc0fdb1810c93b8b2dc6b157ba8c037111f85fb6d6c472d93cd53
Indices use separate /data/garlic/models/Ornith15-cf71f2a8/ paths.
API host tests: 329 checks, 0 failed.
Build: python build_chat.py --ornith-bench
Package ID BSAI00008; 41156608 bytes; SHA256 0061e6ccdbc4ecd8fa3c341e8a4ac476779e569683ffb8135aecd165de46b3ac.
The diagnostic target does not enable native MCP or TLS probing. No changes to the original model or package.
Hardware inference and benchmark are not yet verified.
Rollback: close this application and launch the existing QwopusFlash build. No shared weights are replaced.
