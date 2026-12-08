# N.A.A.G. Registry Production Deployment Guide

## 1. Prerequisites
- Python 3.10+ with `cryptography` (`python3 -m pip install cryptography`).
- Reverse proxy (Nginx / Caddy / Cloud Load Balancer) terminating HTTPS TLS 1.2+ and forwarding to `127.0.0.1:8787`.
- Dedicated persistent storage volume for `--data-dir` (`index.json`, `keyring.json`, `blobs/`).

## 2. Launching the Registry Behind TLS
```bash
python3 registry/naag_registry.py --host 127.0.0.1 --port 8787 --data-dir /var/lib/naag-registry
```
Never bind `naag_registry.py` directly to `0.0.0.0` without TLS termination in front of it. `registry_client.py` enforces `https://` for non-localhost endpoints.

## 3. Security Controls Built Into `naag_registry.py`
- **Passwords:** PBKDF2-HMAC-SHA256 (`100,000` iterations, random 16-byte salt per user).
- **Tokens:** Random 256-bit `naag_...` tokens stored only as SHA-256 hashes with configurable expiry (`ttl`) and `/api/v1/auth/logout` revocation.
- **Immutability & Ownership:** Published versions are immutable (`409 Conflict` on re-upload); scoped packages (`@scope/name`) require scope ownership or explicit owner membership.
- **Archive & Signature Validation:** Every publish verifies `sha256` archive integrity and `Ed25519` signature against `keyring.json`, rejecting revoked keys (`revoked_keys`).
- **Rate Limiting:** Per-IP sliding-window limiter (`429 Too Many Requests`).

## 4. Key Rotation & Revocation
1. Generate a new Ed25519 keypair: `python3 registry/crypto_helper.py keygen <publisher> ./keys`
2. Register the new `key_id` + PEM in `keyring.json`.
3. If an older key is compromised or retired, revoke it via `POST /api/v1/keys/revoke` (adds `key_id` to `revoked_keys`).

## 5. Backup & Recovery
- Snapshot `/var/lib/naag-registry` atomically (`index.json`, `keyring.json`, `blobs/`).
- Do **not** store production `credentials.json`, `.env`, or `.key` private keys in Git or release archives.
