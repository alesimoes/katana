---
for: progress or result of a task
group: tasks
---
When: an answer gave a task id. Call it again until it says finished; the last answer brings the whole result and the pictures.
Not: a reason to call the first tool again: that would start the work twice.
> StudioTaskStatus {"task": "t3"}
- `task`: the id; without it, the list.
- `wait`: seconds to wait for the end before answering; 0 answers now.
Back: waiting, running with the last line of progress, or the result.
Time: up to the wait of the server (50 s, unless it was started with another).
Error: an unknown id: the server was restarted. StudioMake and GameProject go on with the same call; the others start again.
Limit: it does not speed anything up.
