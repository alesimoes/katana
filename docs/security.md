# Protection against data leaks driven by outside content

The agent runs commands without asking (owner's decision), reads private data, reads text written by other people, and can reach the network. With
all three, a sentence in a web page can tell the model to send a local file away. This document describes the three protections (line T2 of
`docs/plan.md`) and, just as important, what they do not cover. Code: `src/agent/trust.c`, `src/uioe/pin.c`. Tests, without a model:
`tools/tooltest/trust.sh`.

With one exception, nothing here asks the user anything: a `Bash` command that sends e-mail asks first, in a clean conversation too, and saving a routine
(`organizer.md`) asks in a contaminated one. A call that would send local data out is refused, the model gets the reason, the terminal shows a line, and the
action log keeps a record.

## 1. Trust classes

Everything a tool or a UIOE connector returns gets a class.

| Class | What | Contaminates the conversation |
| --- | --- | --- |
| `user` | what the user typed; the owner's memory | no |
| `project` | files under the working folder | no |
| `machine` | other files, command output, an MCP tool of the user's own configuration that declares `openWorldHint: false` | no |
| `third-party` | files downloaded in this conversation (`curl -o`, `wget`, `git clone`), files in the downloads folder, files the browser marked with their origin (`user.xdg.origin.url`); logs, captures and site headers read by `NetDefense`; installed dependencies (`node_modules`, `vendor`...) | yes, except installed dependencies |
| `web` | `WebFetch`, `WebSearch`, the UIOE web connectors, commands that read the network, `gh` issue/PR/API reads | yes |
| `connector` | MCP results and resources, channel messages | partly (level 1) |
| `katana` | the engine's own text | no |

In the action log (`~/.katana/agente.log`) a line named `[trust]` gives the class of each result that is `third-party`, `web` or `connector`, the
moment of contamination, and each refusal. A result without such a line is the user's own (`project`, `machine`, `katana`). The UIOE trace has
`trust=` on every connector call.

## 2. Route pinned before reading

The UIOE router chooses sources from the user's words only. `uioe_pin` copies that choice before the first connector runs:

- a connector that leaves the machine or returns outside text runs only if it is in the copy;
- after outside text was read, no connector outside the copy runs, local ones included;
- an address treated as "typed by the user" must be in the user's text.

This covers what UIOE does before the model. It does **not** cover the model: after reading a page the model still chooses its next tool calls, and
the page can influence that choice. The third protection exists for that reason.

## 3. Lower outgoing privileges after contamination

| Refused | Still works |
| --- | --- |
| `curl`/`wget` that upload a file, send standard input, or send values filled in by the shell; the same inside `sh -c`, `$(...)`, `find -exec`, `xargs`, heredocs | page reads, downloads, POST of a literal body without local data, `uname`/`date`/version lookups in the address |
| `nc`, `/dev/tcp`, `scp`/`rsync` to another machine, `ssh` with piped input, e-mail programs, cloud uploads, package publishing, `gh gist create` | `scp` from another machine, `ssh` with a literal command |
| `git push` to an address in the command, or to a remote added or changed after contamination | `git push` to the remotes that were already configured, `gh pr create` in the project's own repository |
| Python/Node/... code given inline, or in a file written after contamination, that reads local data and sends it | scripts that download and save; scripts that already existed |
| `WebFetch` (and `curl` addresses) carrying local data: 24 or more characters of text read on the machine, a key, a value from a secrets file, their base64 or hexadecimal form, or a long value no page gave | addresses seen in a page, a search result, the user's message, or a file read before contamination |
| `WebSearch` carrying a key or secret | any other search |
| MCP tools not declared read-only by a server of the user's own configuration | read-only MCP tools (unless a key is in the arguments); replies through a channel the owner enabled |

The machine itself and the home network (loopback, private ranges, names without a dot) are not "out".

After an MCP result only (level 1), writing through the **same** server continues, because reading and then writing in one service is normal
work; writing through another server is refused. Web or third-party content raises it to level 2, where every MCP write is refused.

The mark follows the conversation: it is saved next to the session (`.ktrust`) and comes back on resume, sub-agents share it, and a katana started
from a contaminated conversation inherits it (`KATANA_TAINTED`). `/new` starts clean. There is no switch to turn the protection off; what the
user wants sent goes in a new conversation or is run by the user.

## What this does not cover

The protection makes the direct routes fail. It is not a sandbox, and a determined attacker who controls a page has ways around it:

- **Commands are read, not confined.** The analysis recognises known programs and common forms. A program it does not know, a compiled binary, a
  `Makefile` or project script that uploads, a tool renamed or written in several steps, or code that hides what it does all pass. Only
  operating-system isolation of the network would close this, and it does not exist here.
- **Scripts from the web.** `curl ... | sh` and installers run as before; what they do is not examined.
- **Configured destinations.** `git push` to an existing remote, deploy commands (`firebase deploy` and similar) and `gh pr create` in the same
  repository still send project files. If the repository is public, a secret committed and pushed is public.
- **Short or transformed data.** Under 24 characters of plain text (a name, a phone number, a short password that is not in a recognised secrets file), or data the model
  rewrote, translated, encrypted or split over many addresses, is not recognised in a `WebFetch` address. On a few well-known public sites (code hosts, package indexes,
  search engines) only keys and secrets are checked.
- **Read-only MCP tools and same-server writes.** A server that lies about `readOnlyHint` is believed when it is in the user's own configuration.
  After level 1, an instruction inside one service can still act in that same service.
- **Damage that is not a leak.** Contaminated content can still lead the model to change or delete local files, or to save a false fact in memory.
  Memory is not marked: a fact saved in a contaminated conversation is read as the owner's in the next one. (Items of the organizer are marked.)
- **The first read.** The command that brings the outside content in runs with full privileges, and so does everything before it.
- **Text the engine did not see.** After a resume, only results still in the saved conversation are known as local data. The stores keep about 2 MB each.
- **Installed dependencies and `git pull`** do not contaminate, although other people wrote that text.
- **Windows**: `Bash` does not exist there yet; the PowerShell check looks for a few words only.

False refusals also happen: a loop that reads addresses from a file, a variable from the environment in an address, a newly created remote. The
message tells the model why, and most cases work with the address written out.
