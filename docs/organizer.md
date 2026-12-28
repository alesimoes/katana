# Personal organizer: tasks, calendar, notes, contacts, routines

`Organizer` (a tool of the agent) and `katana organizer` (the same thing on the command line, without a model) keep the owner's tasks,
reminders, calendar events, notes, contacts and routines, and build the summary of the day. Everything is local, in C, in one text file.
The capability is the module `organizer` (`src/modules/organizer.c`, `docs/modules.md`): `katana module off organizer` removes the tool, the
command and the notices; the data stays on disk. The mail and calendar connector rule below stays in the core.
Code: `src/organizer/` (`store.c` file, `when.c` dates and repetitions, `ics.c` iCalendar, `organizer.c` tool, notices, command). Test without a
model and without network: `tools/tooltest/organizer.sh ./katana`.

## What existed and is reused

| Existing piece | Used for |
|---|---|
| cron parser of `CronCreate` (`src/tools/schedule.c`) and its delivery while the agent is idle (`ct_idle_line`) | routines and notices. `CronCreate` itself stays as it was: it lives only in the session |
| `PushNotification` (`src/tools/notify.c`) | the notice: the desktop application, or `notify-send` |
| the secret filter of the memory (`mem_secret`) | an item that looks like a password or key is refused |
| MCP connector cards (`src/uioe/card.c`) | external mail and calendar, two new domains |
| trust classes (`src/agent/trust.c`) | text written by other people inside an imported calendar |

`Remember` stays the place for facts about the user; the organizer is for things with a date, a state or an address. `TodoWrite` stays the model's
own plan.

## Items

| Kind | Id | Fields |
|---|---|---|
| task | `t1` | title, text, `when` (due date, time optional), `repeat`, `remind`, priority, tags |
| reminder | `r2` | title, text, `when` (a date alone means 09:00), `repeat` |
| event | `e3` | title, text, `when`, `end` (default one hour), `repeat`, `remind`, location, people, tags |
| note | `n4` | title, text, tags |
| contact | `c5` | title (the name), email, phone, birthday, text, tags |
| routine | `u6` | title, text (the prompt), `cron`, or `when` with a time and `repeat` daily, weekdays or weekly |

Actions: `summary`, `add`, `list`, `show`, `search`, `update`, `done`, `reopen`, `delete`, `restore`, `import`, `export`.

- `when` takes `YYYY-MM-DD`, `YYYY-MM-DD HH:MM`, `HH:MM` (the next time it comes), `today`, `tomorrow`, a weekday (English or Portuguese) with an
  optional time, and `+30m`, `+2h`, `+3d`. Every answer shows the weekday, so a wrong date is visible.
- `repeat` takes `daily`, `weekdays`, `weekly`, `biweekly`, `monthly`, `yearly` or an RRULE: `FREQ` from `DAILY` to `YEARLY`, `INTERVAL`, `COUNT`, `UNTIL`,
  `BYDAY` (with ordinals in monthly rules and in yearly rules with a month), `BYMONTHDAY`, `BYMONTH`, `BYSETPOS` (monthly), `WKST`. Repetitions are computed in the
  event's own time zone. `delete` with `when` skips one date. `done` on a repeating task moves it to the next date.
- `add` of an event says which events it conflicts with. The same item added twice is not duplicated.
- `delete` keeps a copy; `restore` brings it back with the same id.

```
katana organizer                                             # the summary of today
katana organizer add kind=event Dentist when="friday 14:00" end=+45m remind=60
katana organizer add kind=routine Morning cron="0 8 * * 1-5" text="Give me the summary of the day and my unread mail"
katana organizer list kind=event from=2027-01-01 to=2027-01-31
```

The file is `~/.katana/organizer/organizer.txt` (`KATANA_ORGANIZER` changes it), mode 0600, one line per item. It is written under a lock, to a
temporary file that replaces the old one, so several sessions can use it. A line katana does not understand is kept. It is not encrypted.

## Notices and routines

While a conversation is open and idle (console, desktop, web), due reminders, and events and tasks with `remind`, appear as notifications, once, whichever session
sees them first; one that was missed appears later, marked `(late)`. A routine's prompt starts a turn as if the user had asked. If no session
was open at that time it still runs when one opens within 12 hours; after that it waits for the next time. Headless runs (`katana -p`) never run
routines.

With no katana open nothing fires by itself. To get the notifications anyway, run `katana organizer tick` every minute. katana does not install this:

```
* * * * * DISPLAY=:0 DBUS_SESSION_BUS_ADDRESS=unix:path=/run/user/1000/bus /home/me/.local/bin/katana organizer tick >/dev/null 2>&1
```

`tick` only notifies: it never starts a model. For a routine it says that it is due. When it has no way to show a notice it changes nothing and exits with 1.

## iCalendar

`import` reads events and tasks (`VEVENT`, `VTODO`): time zones (system names, common Outlook names, otherwise the standard offset written in the file, with a
warning), all-day events, `DURATION`, repetitions, `EXDATE`, changed and cancelled occurrences, alarms before the start, folded lines, Latin-1 files. The `UID` identifies an
entry: importing again updates instead of duplicating, and the file's version wins, except that a reminder set here stays when the file has none. A rule katana cannot expand is
kept and shown with its first date only; `RDATE` is ignored; both are counted in the answer. Limits: 16 MB, 10000 entries.

`export` writes events and tasks with `METHOD:PUBLISH`, one-off times in UTC and repeating ones with their time zone. **People are left out**, because a
calendar program that opens a file with attendees may send them invitations. It replaces an existing file only if that file is a calendar.

## External mail and calendars: connector cards, read-only

katana has no mail or calendar client. An MCP server is configured in the user's `~/.katana/mcp.json`, with the credential in an environment variable, never in the file
or in the repository:

```json
{"mcpServers": {"mail": {"command": "my-mail-server", "env": {"MAIL_TOKEN": "${MAIL_TOKEN}"}}}}
```

and a card, `~/.katana/connectors/mail.conn`, says what it is (all fields: `uioe.md` 3.8.5):

```
server: mail
domain: mail                     # mail or calendar
answers: fact
sensitive: yes
auto: none                       # nothing is read before the model asks
sends: terms
reads: search_mail, get_message  # tools you declare read-only when the server does not mark them
write: none                      # the default
query unread(period):
  tool: search_mail   args: {"unread": true, "since": $period.start}
  returns: rows(from, subject, date)
  about: nao lidos, unread
```

| Call | `write: none` (default) | `write: confirm` |
|---|---|---|
| tool the server marks `readOnlyHint`, or named in `reads:` of a user's card | runs | runs |
| any other tool (send, reply, delete, create event) | refused, with the reason | asks every time, showing the arguments; with nobody to ask, refused |

- A server without a card whose name, or whose tool's name, contains a mail or calendar word (mail, gmail, imap, smtp, outlook, calendar, caldav...) follows the first column.
- A card that came with a project cannot allow writing nor declare tools as read-only.
- A server that marks a sending tool as read-only is believed, as everywhere else in the MCP client.
- The card is a file of the user's: a command of the agent could change it, as it could change `mcp.json`. The rule stops ordinary calls; it is not a sandbox.
- `Bash` commands that send mail (`mail`, `mutt`, `sendmail`, `msmtp`, `swaks`...) also ask first. This reads the command: a script that sends mail by itself is not recognised.
- The summary of the day does not contain external data. It names the external servers that have a card, and the model reads them with their own tools.

## Text from other people

An invitation is text written by someone else. Items imported from the downloads folder, from a file with an organizer or attendees, or created in a conversation that
had read outside content are marked `[from outside]`; showing one contaminates the conversation (`security.md`), so local data is not sent out afterwards.
In a contaminated conversation, saving or changing a routine asks the user, since its prompt would run in later, clean conversations.

## Limits

- No model run: whether the models choose the tool by themselves, and fill the dates well, was not measured. It is not in the training data.
- Not tested against a real mail or calendar server, nor with files exported by each calendar product.
- No synchronization (CalDAV, CardDAV), no vCard, no free-time search. The desktop has no calendar screen: it shows the tool's text and the notifications.
- One occurrence of a series cannot be edited, only skipped; add a separate event for the new time.
- Windows: no file lock between processes and only the machine's zone and UTC; not compiled there.
- In plan mode the whole tool is refused, reads included.
