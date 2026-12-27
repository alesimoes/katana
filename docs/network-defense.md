# Network and web defense (`src/defense/net/`, tool `NetDefense`)

Defensive only: it looks at this machine, at files (logs, captures, code) and at the user's own site. There is no exploitation, no scan of
other hosts, no password guessing and no load generation. Linux only; on Windows the tool answers that it is not available. `KATANA_NETDEF=0`
turns it off and removes it from the tool list.

The tool is called by name with `op`; the prompt carries only the short signature, and a call without `op` returns the list.

| `op` | What it does | Code |
| --- | --- | --- |
| `host` | Read-only audit of this machine: listening ports and the program behind each, firewall, SSH server, pending updates, permissions, kernel settings, neighbour table. `check` picks some of them, `ruleset` reads a saved `nft list ruleset` or `iptables-save`, `root` audits a mounted system image | `host.c` |
| `log` | Login (syslog, ISO dates), web access (common, combined, JSON lines) and kernel firewall logs: guessing, a login that worked after failures, spread campaigns, injection attempts, search for hidden pages | `log.c` |
| `pcap` | pcap (both byte orders) and pcapng, IPv4 and IPv6: port scans, SYN flood, ARP and DHCP fraud, forged name answers, data inside DNS, generated domains, beacons, amplification, clear-text logins (the password is never shown), old TLS | `pcap.c` |
| `rules` | Checks a file of the user's own intrusion rules; without a file, explains the language | `rules.c` |
| `code` | Line checks for common web flaws (injection, XSS, SSRF, path traversal, deserialization, secrets, TLS turned off, C copies, containers, pipelines) and whether request data reaches the line. Login, sessions and tokens stay in `AuthRef` | `code.c` |
| `site` | Certificate, TLS versions, security headers and cookie flags of one address | `site.c` |
| `headers` | The same header review over a saved answer (`curl -sI address > headers.txt`) | `site.c` |
| `model` | Threat model (STRIDE) from declared parts and flows, scored by fixed rules, each threat with a defence and a check | `model.c` |
| `attack` | Catalog of attacks: signs, where to see them, prevention, first response | `model.c` |

`base.c` holds what they share: the findings report (severity, evidence, what to do, and always a "Not checked" list), the cleaning of
outside text, the hiding of secrets, address ranges, and running system commands without a shell and with a time limit.

## Module

The whole capability is in `src/defense/net/` (data in `data/defense/net/`). `katana.c` includes one file, `module.c`, which includes the rest and
`tool.c` (the tool declaration, the dispatch and the switch `KATANA_NETDEF=0`). katana has no module registry yet, so the core still names the
tool in these places, which the registry has to take over:

- `src/tools/table.c` (entry in `g_ct`, argument aliases, `nd_off`) and `src/tools/toolsearch.c` (`nd_off`);
- `src/agent/`: `flow.c` (flow class), `loop.c` (read-only in plan mode), `trust.c` (address gate and origin class), `knote.c` (external output),
  `callgrammar.c` (length limit of `input`);
- `desktop-qt/qml/Verbs.js` (label) and `tools/release/package-linux.sh` (data folder).

## The only operation that opens a connection

`op=site` runs freely on localhost. Any other address needs both `own=true` (the user said it is theirs) and a confirmation in the terminal or
the app, asked every time; without a keyboard the answer is no. It takes one address, never a range or a list, makes one page request and one
TLS handshake per version, and does not follow redirects. A declaration of ownership cannot be verified by katana.

## Rules

```
rule many-logins
  on: auth
  when: result = fail
  unless: src = 10.0.0.0/8
  count: 20 in 5m by src distinct user
  severity: medium
  text: One address tries many accounts
  do: Limit attempts per address and account
```

`NetDefense(op="rules")` prints every event kind, field and operator. The built-in rules are `data/defense/net/default.rules`, the code checks
`data/defense/net/code.txt`, the catalog `data/defense/net/attacks.txt`; all are plain text, and `KATANA_NETDEF_DIR` points to another folder.

## Limits

- It reads what already exists: it is not a live monitor and does not capture traffic or block anything.
- pcap: no decryption, no IP defragmentation; content rules see the first 3072 bytes of each direction of a connection.
- Logs: compressed files and the binary journal must be exported first (`zcat`, `journalctl -o short-iso`).
- host: the owner of other users' ports, the firewall rules and some files need root; what could not be read is listed as not checked. It
  compares no package with a vulnerability database.
- code: works line by line, and follows request data only inside one file; it gives places to read, with false positives and misses.
- site: no login, no cipher-by-cipher test, no certificate revocation.
- A report without findings is not proof of safety. Text in logs, captures and headers was written by outsiders: these results are class
  `third-party` in `docs/security.md`.

## Test

`sh tools/tooltest/netdefense.sh [katana]`: isolated build under ASan and UBSan, inputs generated by `tools/nettest/gen.py`, HTTPS servers only on
127.0.0.1, damaged captures and logs; with the binary, also the tool path. No model was run and nothing was measured.
