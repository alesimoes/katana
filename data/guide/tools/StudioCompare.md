---
for: which of two pictures or techniques is closer to a reference picture
ask: "qual dos dois ficou mais parecido com a foto?"
acts: compara|compare|parecido+foto|imagem|referencia|reference|photo
group: look
---
When: there is a reference picture with the same framing.
Not: to choose what looks nicer; the user decides that.
> StudioCompare {"reference": "ref.png", "a": "one.png", "b": "two.png", "out": "compare"}
- `a`, `b`: pictures, or techniques drawn now from `file`.
Back: the numbers, the closer one, and the three side by side.
Time: seconds.
Error: pictures of another size or framing are refused.
Limit: closer is not better.
