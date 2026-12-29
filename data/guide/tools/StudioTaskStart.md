---
for: start a long call and get its id at once
group: tasks
---
When: you want to go on talking while something long runs.
Not: needed for normal calls: a call that takes long becomes a task by itself.
> StudioTaskStart {"tool": "StudioMake", "arguments": {"request": "cadeira vermelha de madeira"}}
- `tool`, `arguments`: the other tool and its arguments.
Back: the id, like t3.
Time: at once.
Error: a name that is not a tool of this server is refused.
Limit: one heavy task runs at a time, three in all; the others wait. Tasks end when the server ends.
